#include "denoiser.hpp"
#include "cadence.hpp"
#include "spectrum.hpp"
#include "network.hpp"
#include "kernel.hpp"
#include "temporal_ptx.hpp"
#include <cstddef>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <dlfcn.h>
#include <stdexcept>
#include <string>

namespace vocum {
namespace {

// Load the system's 64-bit CUDA driver at runtime so the panel can launch independently.
using DevicePtr = std::uint64_t;
using Handle = void*;
struct DeviceUuid { unsigned char bytes[16]; };

class Driver {
    void* library = nullptr;

    template<typename T>
    T symbol(const char* name) {
        auto address = dlsym(library, name);
        if (!address) throw std::runtime_error(std::string("NVIDIA driver is missing ") + name);
        return reinterpret_cast<T>(address);
    }

public:
    Driver() {
        library = dlopen("libcuda.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!library)
            throw std::runtime_error("Could not load the NVIDIA CUDA driver (libcuda.so.1). Check the host NVIDIA driver with nvidia-smi -L.");
        try {
            init = symbol<decltype(init)>("cuInit");
            getError = symbol<decltype(getError)>("cuGetErrorString");
            count = symbol<decltype(count)>("cuDeviceGetCount");
            device = symbol<decltype(device)>("cuDeviceGet");
            name = symbol<decltype(name)>("cuDeviceGetName");
            attribute = symbol<decltype(attribute)>("cuDeviceGetAttribute");
            uuid = reinterpret_cast<decltype(uuid)>(dlsym(library, "cuDeviceGetUuid_v2"));
            if (!uuid) uuid = reinterpret_cast<decltype(uuid)>(dlsym(library, "cuDeviceGetUuid"));
            busId = reinterpret_cast<decltype(busId)>(dlsym(library, "cuDeviceGetPCIBusId"));
            create = symbol<decltype(create)>("cuCtxCreate_v2");
            destroy = symbol<decltype(destroy)>("cuCtxDestroy_v2");
            load = symbol<decltype(load)>("cuModuleLoadData");
            function = symbol<decltype(function)>("cuModuleGetFunction");
            allocate = symbol<decltype(allocate)>("cuMemAlloc_v2");
            upload = symbol<decltype(upload)>("cuMemcpyHtoD_v2");
            download = symbol<decltype(download)>("cuMemcpyDtoH_v2");
            launch = symbol<decltype(launch)>("cuLaunchKernel");
        } catch (...) {
            dlclose(library);
            throw;
        }
    }
    ~Driver() { dlclose(library); }
    int (*init)(unsigned);
    int (*getError)(int,const char**);
    int (*count)(int*);
    int (*device)(int*,int);
    int (*name)(char*,int,int);
    int (*attribute)(int*,int,int);
    int (*uuid)(DeviceUuid*,int);
    int (*busId)(char*,int,int);
    int (*create)(Handle*,unsigned,int);
    int (*destroy)(Handle);
    int (*load)(Handle*,const void*);
    int (*function)(Handle*,Handle,const char*);
    int (*allocate)(DevicePtr*,std::size_t);
    int (*upload)(DevicePtr,const void*,std::size_t);
    int (*download)(void*,DevicePtr,std::size_t);
    int (*launch)(Handle,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,Handle,void**,void**);

    std::vector<Gpu> devices() const {
        check(init(0), "Initializing CUDA (check nvidia-smi and the kernel driver)");
        int n = 0;
        check(count(&n), "Counting CUDA devices");
        std::vector<Gpu> result;
        for (int i = 0; i < n; ++i) {
            int handle, major, minor;
            if (device(&handle, i) || attribute(&major, 75, handle) || attribute(&minor, 76, handle)
                || major * 10 + minor < 52) continue;
            char model[256]{}, bus[32]{};
            if (name(model, sizeof(model), handle)) continue;
            if (!busId || busId(bus, sizeof(bus), handle)) bus[0] = 0;
            // Driver order can change between enumeration and launch. Keep
            // unidentified cards available only to the automatic selection.
            std::string id;
            DeviceUuid value{};
            if (uuid && !uuid(&value, handle)) {
                constexpr char hex[] = "0123456789abcdef";
                id = "GPU-";
                for (int j = 0; j < 16; ++j) {
                    if (j == 4 || j == 6 || j == 8 || j == 10) id += '-';
                    id += hex[value.bytes[j] >> 4];
                    id += hex[value.bytes[j] & 15];
                }
            }
            result.push_back({id, model, bus, handle});
        }
        return result;
    }

    void check(int result, const char* operation) const {
        if (result == 0) return;
        const char* description = nullptr;
        getError(result, &description);
        throw std::runtime_error(std::string(operation) + " failed: " +
            (description ? description : "NVIDIA driver error") + " (CUDA " + std::to_string(result) + ").");
    }
};
}

std::vector<Gpu> listGpus() { return Driver{}.devices(); }

namespace {
struct Cuda {
    Driver driver;
    Handle encode = nullptr, project = nullptr, step = nullptr, decode = nullptr;
    DevicePtr params = 0, memory = 0;
    temporal::Input data{};
    temporal::Mask bands{};
    Handle context = nullptr;
    Handle kernel = nullptr;
    DevicePtr input = 0, output = 0;
    Gains masks{};
    std::string deviceName;
    std::vector<std::string> models;
    int activeIndex = -1;

    ~Cuda() {
        // We own this context. Destroying it releases its module and both device
        // buffers, including if startup failed after a partial allocation.
        if (context) driver.destroy(context);
    }

    void initialize(Model model, bool switchable, const std::string& gpuId) {
        const auto cards = driver.devices();
        for (const auto& card : cards) models.push_back(card.name);
        if (!gpuId.empty() && std::count_if(cards.begin(), cards.end(),
               [&](const Gpu& gpu) { return gpu.id == gpuId; }) != 1)
            throw std::runtime_error("The selected NVIDIA GPU is unavailable. Choose another GPU or Automatic in Settings → Microphone.");
        for (std::size_t index = 0; index < cards.size(); ++index) {
            const auto& gpu = cards[index];
            if (!gpuId.empty() && gpu.id != gpuId) continue;
            // Blocking waits keep the audio worker from busy-spinning on the CPU.
            Handle opened = nullptr;
            const int result = driver.create(&opened, 4, gpu.device);
            // Enumeration can include a busy or exclusive card. Automatic
            // may try the next one, but never redirect a pinned session.
            if (result && gpuId.empty() && index + 1 < cards.size()) continue;
            driver.check(result, "Opening GPU context");
            context = opened;
            deviceName = gpu.name;
            activeIndex = static_cast<int>(index);
            if (cards.size() > 1 && !gpu.bus.empty()) deviceName += " · PCI " + gpu.bus;
            break;
        }
        if (!context) throw std::runtime_error("No available NVIDIA CUDA GPU with compute capability 5.2 or newer.");
        // The two CUDA networks share this context. Load
        // and verify the kernels before the graph starts, never on a switch.
        if (switchable || model == Model::Temporal) initializeTemporal();
        if (!switchable && model == Model::Temporal) return;
        Handle module;
        driver.check(driver.load(&module,spectralMaskPtx), "Compiling the denoising network on the NVIDIA driver");
        driver.check(driver.function(&kernel,module,"spectral_mask"), "Loading denoising kernel");
        driver.check(driver.allocate(&input,sizeof(Features)), "Reserving GPU feature buffer");
        driver.check(driver.allocate(&output,sizeof(Gains)), "Reserving GPU mask buffer");

        Features probe{};
        for (int k=0; k<bins; ++k) for (int j=0;j<features;++j)
            probe[k][j] = float(((k*31+j*13) % 63)-31)/17.f;
        infer(probe);
        for (int k=0; k<bins; ++k) {
            if (!std::isfinite(masks[k]) || std::abs(masks[k]-predict(probe[k].data())) > .001f)
                throw std::runtime_error("CUDA neural network startup check failed (prediction mismatch).");
        }
    }

    void initializeTemporal() {
        Handle module;
        driver.check(driver.load(&module, temporalPtx), "Compiling Temporal kernels");
        driver.check(driver.function(&encode,module,"encode"), "Loading Temporal encoder");
        driver.check(driver.function(&project,module,"project"), "Loading Temporal projection");
        driver.check(driver.function(&step,module,"recurrent_step"), "Loading Temporal state update");
        driver.check(driver.function(&decode,module,"decode"), "Loading Temporal decoder");
        constexpr auto bytes = temporal::parameters * sizeof(float);
        driver.check(driver.allocate(&params,bytes), "Reserving model memory");
        driver.check(driver.upload(params,temporal::weights(),bytes), "Uploading Temporal model");
        driver.check(driver.allocate(&memory,sizeof(temporal::Memory)), "Reserving Temporal state");
        temporal::Memory probe{};
        driver.check(driver.upload(memory,&probe,sizeof(probe)), "Initializing Temporal state");
        for (int frame=0; frame<4; ++frame) {
            for (int j=0; j<temporal::inputs; ++j)
                probe.input[j] = data[j] = float(((frame*31+j*13)%63)-31)/17.f;
            temporal::reference(probe);
            inferTemporal();
            for (int k=0; k<temporal::bands; ++k) {
                if (!std::isfinite(bands[k]) || std::abs(bands[k]-probe.output[k]) > .001f)
                    throw std::runtime_error("Temporal CUDA prediction did not match the reference.");
            }
        }
        probe = {};
        driver.check(driver.upload(memory,&probe,sizeof(probe)), "Resetting Temporal state");
    }

    void inferTemporal() {
        driver.check(driver.upload(memory+offsetof(temporal::Memory,input),data.data(),sizeof(data)),
                     "Sending Temporal features");
        auto launch = [this](Handle fn, unsigned threads, void** args) {
            constexpr unsigned block = 128;
            driver.check(driver.launch(fn,(threads+block-1)/block,1,1,block,1,1,0,nullptr,args,nullptr),
                         "Running Temporal network");
        };
        void* io[] = {&params,&memory};
        launch(encode,32*temporal::width,io);
        for (int layer=0; layer<2; ++layer) {
            void* matrices[] = {&params,&memory,&layer};
            void* state[] = {&memory,&layer};
            launch(project,32*2*temporal::gates,matrices);
            launch(step,temporal::width,state);
        }
        launch(decode,32*temporal::bands,io);
        driver.check(driver.download(bands.data(),memory+offsetof(temporal::Memory,output),sizeof(bands)),
                     "Reading Temporal gains");
        for (int k=0; k<bins; ++k) masks[k] = bands[temporal::band(k)];
    }

    void infer(const Features& observations) {
        driver.check(driver.upload(input, observations.data(), sizeof(observations)), "Sending spectral features to CUDA");
        void* args[] = {&input, &output};
        constexpr unsigned threads = 64;
        driver.check(driver.launch(kernel,(bins+threads-1)/threads,1,1,threads,1,1,0,nullptr,args,nullptr),
                     "Running CUDA denoising network");
        driver.check(driver.download(masks.data(),output,sizeof(masks)), "Reading CUDA speech masks");
    }
};

}

struct Denoiser::Impl {
    Model model;
    Spectrum spectrum;
    Gains masks{};
    std::unique_ptr<Cuda> gpu;
    std::unique_ptr<cadence::Cadence> cadence;
    std::unique_ptr<temporal::Memory> cpu;
    bool primed, audible;

    Impl(Model choice, bool switchable, const std::string& gpuId)
        : model(choice), primed(choice == Model::Cadence), audible(primed) {
        if (switchable || choice == Model::Cadence) cadence = std::make_unique<cadence::Cadence>();
        try {
            gpu = std::make_unique<Cuda>();
            gpu->initialize(choice == Model::Cadence ? Model::Temporal : choice, switchable, gpuId);
        } catch (const std::runtime_error&) {
            // Only Cadence with Automatic GPU selection supports CPU inference.
            // Never redirect a pinned device or silently replace a CUDA filter.
            if (choice != Model::Cadence || !gpuId.empty()) throw;
            gpu.reset();
            cpu = std::make_unique<temporal::Memory>();
        }
    }

    void analyze(const float* input) {
        if (model == Model::Classic) {
            spectrum.analyze(input);
            gpu->infer(spectrum.observations);
        } else if (gpu) {
            spectrum.analyze(input, &gpu->data);
            gpu->inferTemporal();
        } else {
            temporal::Input features;
            spectrum.analyze(input, &features);
            std::copy(features.begin(), features.end(), cpu->input);
            temporal::reference(*cpu);
            for (int k = 0; k < bins; ++k) masks[k] = cpu->output[temporal::band(k)];
        }
        if (gpu) masks = gpu->masks;
    }

    void process(const float* input, float* output, float strength, const Gains* echo) {
        analyze(input);
        // Keep the short overlap current for live switches. All three paths
        // return the same previous block. Never blend in an undelayed dry mic.
        if (gpu) spectrum.reconstruct(masks, strength, output, echo, model != Model::Classic);
        const bool active = model == Model::Cadence;
        if (!active && !audible) {
            primed = false;
            return;
        }
        if (!primed) cadence->reset();
        std::array<float,hop> enhanced;
        cadence->process(input, enhanced.data(), strength, &masks, echo);
        if (active && audible) {
            std::copy(enhanced.begin(), enhanced.end(), output);
        } else if (primed) {
            for (int i = 0; i < hop; ++i) {
                const float t = float(i) / (hop - 1);
                output[i] += (active ? t : 1.f - t) * (enhanced[i] - output[i]);
            }
        }
        audible = active && primed;
        primed = active;
    }
};

Denoiser::Denoiser(Model model, bool switchable, const std::string& gpuId)
    : impl(std::make_unique<Impl>(model, switchable, gpuId)) {}
Denoiser::~Denoiser() = default;
std::string Denoiser::gpuName() const { return impl->gpu ? impl->gpu->deviceName : std::string{}; }
const std::vector<std::string>& Denoiser::gpuModels() const {
    static const std::vector<std::string> empty;
    return impl->gpu ? impl->gpu->models : empty;
}
int Denoiser::gpuIndex() const { return impl->gpu ? impl->gpu->activeIndex : -1; }
void Denoiser::setModel(Model model) {
    if (impl->model == model) return;
    auto& gpu = impl->gpu;
    if (!gpu || !gpu->memory || !gpu->kernel) throw std::logic_error("This denoiser was built for one model.");
    // Temporal and Cadence share the same uninterrupted Temporal history.
    if (impl->model == Model::Classic) {
        static constexpr temporal::Memory empty{};
        gpu->driver.check(gpu->driver.upload(gpu->memory, &empty, sizeof(empty)), "Resetting Temporal state");
    }
    if (model == Model::Classic || impl->model == Model::Classic) impl->spectrum.resetModelHistory();
    impl->model = model;
}
VoiceFrame Denoiser::frame() const { return impl->spectrum.view(impl->masks); }
void Denoiser::process(const float* input, float* output, float strength, const Gains* echo) {
    impl->process(input, output, std::clamp(strength, 0.f, 1.f), echo);
}

}
