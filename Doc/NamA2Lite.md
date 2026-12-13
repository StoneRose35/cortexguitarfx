# NAM A2-Lite

Select **NAM A2 Lite** like any other effect. It can be placed in any
pedalboard slot and used with the existing routing modes. Its Volume parameter
controls the model output; bypass passes the input through unchanged.

The firmware embeds the A2-Lite example test capture supplied with
nam-a2-engine. It is not a runtime model loader. The model runs at 48 kHz,
is initialized and prewarmed during program changes, and has independent
signal history for each instance.

NAM is CPU-intensive. The upstream engine reports about 44% of a 480 MHz
Daisy Seed for one 16-frame A2-Lite instance under its benchmark conditions;
actual load depends on memory placement and the other effects. Check the
device's CPU load and audio for underruns when combining effects; multiple
NAM instances or expensive combinations may exceed the real-time budget.
Hardware performance for this integration has not been measured.

The vendored engine and example capture are from nam-a2-engine revision
`f23d2c65a620bb43236536db707df925ee7a8263`; their licenses and notices are
in `third_party/nam_a2lite/`. Run `make test-nam` for the host integration
tests.
