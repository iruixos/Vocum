#include "denoiser.hpp"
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
    int (*create)(Handle*,unsigned,int);
    int (*destroy)(Handle);
    int (*load)(Handle*,const void*);
    int (*function)(Handle*,Handle,const char*);
    int (*allocate)(DevicePtr*,std::size_t);
    int (*upload)(DevicePtr,const void*,std::size_t);
    int (*download)(void*,DevicePtr,std::size_t);
    int (*launch)(Handle,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,Handle,void**,void**);

    void check(int result, const char* operation) const {
        if (result == 0) return;
        const char* description = nullptr;
        getError(result, &description);
        throw std::runtime_error(std::string(operation) + " failed: " +
            (description ? description : "NVIDIA driver error") + " (CUDA " + std::to_string(result) + ").");
    }
};
}

struct Denoiser::Impl {
    Model model;
    explicit Impl(Model choice) : model(choice) {}
    Driver driver;
    Handle encode = nullptr, project = nullptr, step = nullptr, decode = nullptr;
    DevicePtr params = 0, memory = 0;
    temporal::Input data{};
    temporal::Mask bands{};
    Handle context = nullptr;
    Handle kernel = nullptr;
    DevicePtr input = 0, output = 0;
    Spectrum spectrum;
    Gains masks{};
    std::string deviceName;

    ~Impl() {
        // We own this context. Destroying it releases its module and both device
        // buffers, including if startup failed after a partial allocation.
        if (context) driver.destroy(context);
    }

    void initialize(bool switchable) {
        driver.check(driver.init(0), "Initializing CUDA (check nvidia-smi and the kernel driver)");
        int count = 0;
        driver.check(driver.count(&count), "Counting CUDA devices");
        for (int i=0; i<count; ++i) {
            int device, major, minor;
            driver.check(driver.device(&device, i), "Selecting GPU");
            driver.check(driver.attribute(&major,75,device), "Reading GPU compute capability");
            driver.check(driver.attribute(&minor,76,device), "Reading GPU compute capability");
            if (major*10+minor < 52) continue;
            char name[256]{};
            driver.check(driver.name(name,sizeof(name),device), "Reading GPU name");
            // Blocking waits keep the audio worker from busy-spinning on the CPU.
            driver.check(driver.create(&context,4,device), "Opening GPU context");
            deviceName = name;
            break;
        }
        if (!context) throw std::runtime_error("No available NVIDIA CUDA GPU with compute capability 5.2 or newer.");
        // Both networks share this context and the overlap-add buffer. Load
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

Denoiser::Denoiser(Model model, bool switchable) : impl(std::make_unique<Impl>(model)) {
    impl->initialize(switchable);
}
Denoiser::~Denoiser() = default;
std::string Denoiser::gpuName() const { return impl->deviceName; }
void Denoiser::setModel(Model model) {
    if (impl->model == model) return;
    if (!impl->memory || !impl->kernel) throw std::logic_error("This denoiser was built for one model.");
    if (model == Model::Temporal) {
        static constexpr temporal::Memory empty{};
        impl->driver.check(impl->driver.upload(impl->memory, &empty, sizeof(empty)), "Resetting Temporal state");
    }
    impl->spectrum.resetModelHistory();
    impl->model = model;
}
VoiceFrame Denoiser::frame() const { return impl->spectrum.view(impl->masks); }
void Denoiser::process(const float* input, float* output, float strength, const Gains* echo) {
    bool recurrent = impl->model == Model::Temporal;
    impl->spectrum.analyze(input, recurrent ? &impl->data : nullptr);
    if (recurrent) impl->inferTemporal();
    else impl->infer(impl->spectrum.observations);
    impl->spectrum.reconstruct(impl->masks, std::clamp(strength, 0.f, 1.f), output, echo, recurrent);
}

}
