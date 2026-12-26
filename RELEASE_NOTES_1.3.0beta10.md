![Vocum Beta](resources/readme-header-beta.png)

# Vocum 1.3.0 Beta 10

## What’s new

- Try Cadence in the noise filter menu. It combines GigaEdge Enhance with Vocum’s Temporal model to reduce fan noise, hum and typing during speech.
- Cadence works on the CPU and can use NVIDIA acceleration for the Temporal part. Temporal and Classic still use CUDA. Your saved choice stays in place.
- For lower delay, stop filtering and listening, then enable **Settings → Microphone → Request shorter PipeWire buffers**. Turn it off if you hear crackles. The filter itself still adds one 10 ms block.
- Compare the filters in Settings → Voice & Filter with headphones. Use the same suppression level and try speaking softly between key presses.

## Testing

Choose Cadence before starting on a computer without CUDA. Use Automatic under Settings → Microphone if your saved GPU is missing. Run `vocum --check-cadence` to test the filter without a microphone. Report the edition, CPU, measured time and PipeWire buffer size. Keep device IDs and recordings private.

## Credits

Cadence uses Giga’s GigaEdge Enhance quality48 model and adapts Zazen9’s Accordance inference code. See [Cadence](engine/CADENCE.md) and [third-party notices](THIRD-PARTY.md).
