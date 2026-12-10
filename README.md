# SIOFx

SIOFx (Single I/O Fx) is a Windows x64 host for a single mono or stereo ASIO route with up to four serial VST3 effects.

On first launch, SIOFx imports your settings and Waves catalog from the previous MonoIO installation if those files are missing from the SIOFx application-data folder. The original files are preserved.

## Build and run

Install Visual Studio 2022 with Desktop development with C++, a Windows SDK, CMake 3.25 or newer, and Git. Run these commands in the project directory.

```powershell
cmake --preset windows-x64
cmake --build --preset release --parallel 4
ctest --preset release
& '.\out\build-siofx\SIOFx_artefacts\Release\SIOFx.exe'
```

CMake fetches the pinned JUCE 8.0.18 security revision and applies [the SIOFx JUCE patch](cmake/juce-realtime.patch). The pinned JUCE copy includes the Steinberg ASIO headers and VST3 SDK. For an offline configure, point `-DSIOFX_JUCE_SOURCE=<path>` at a writable checkout of the same revision. SIOFx does not install drivers or plugins.

After moving or renaming the workspace folder, you can still run the existing release executable. Before building again, move `out/build-siofx` aside and configure a new build in the renamed workspace. Set `SIOFX_JUCE_SOURCE` to the checkout's new path if you are reusing the local copy under `out/dependencies/JUCE`.

## Use

1. Choose an ASIO driver, set **Format** to **Mono** or **Stereo**, and select the inputs, outputs, sample rate, and block size. Each stereo choice pairs two adjacent ASIO channels in left-to-right order. Choose **Start**. Stop the stream before editing its route, then start again to negotiate and prepare the new route.
2. Choose **Load** in any slot. The browser searches standard VST3 locations by bundle name and folder. **Browse file…** opens a VST3 file or bundle from another folder. Selecting a bundle with multiple effects opens a searchable list of its effects.
3. Use **Open editor** for the effect’s native Windows editor. **Bypass**, **Mute**, and master gain take effect on subsequent audio blocks. Loading a compatible replacement or removing a slot briefly restarts a running stream.
4. Set **Mute** before enabling a route that could create an acoustic or electrical feedback loop.

For Waves, click **All Waves** in the plugin browser once. The searchable catalog appears automatically the next time you open **Load**, including after a restart. Click **Rescan Waves** after installing or updating Waves effects. Click **Bundles** to browse other VST3 plugins. Each Waves entry shows its source shell and version. Choose an effect variant that matches the route format. The catalog is stored in the SIOFx application-data folder as `waves-catalog.xml`. [Waves installation locations](https://www.waves.com/support/how-to-use-waves-plugins-when-using-custom-vst-folder)

Configurations written before the Waves class-ID fix restore existing Waves slots with default plugin settings. Earlier builds could save one Waves effect's settings under another effect's name. SIOFx preserves the old configuration as `config.before-waves-identity.xml` before saving the upgraded configuration.

Only the selected ASIO channel or pair is activated. Effects must accept the selected mono or stereo format, with extra audio buses disabled. A loaded effect that cannot switch to the selected format is bypassed and shows an error in its slot. A rejected processing block, non-finite effect output, or catchable C++ exception latches a fault in its slot and passes that stage’s dry input downstream. Stop and start to retry a faulted effect. A plugin crash, hang, or allocation inside a third-party binary is outside the host’s real-time and fault guarantees.

SIOFx starts stopped. It saves the last successfully started route, gain, mute, slot order, plugin identity, bypass, serialized state, and editor geometry and visibility. Plugin state is captured after the stream stops and at normal shutdown. Settings live under the current user’s application-data folder in `SIOFx/config.xml`. A missing device or plugin is shown in the UI and can be replaced. A driver reset stops the route so it can be prepared again before restarting.

## Verification

`SIOFx.Realtime` exercises channel isolation, gain and mute, bounded timing statistics, fault rollback, and 128 simulated reconfigurations. It counts global C++ allocations on the test callback thread. `SIOFx.VST3` loads the test fixture through the VST3 host, checks unity and serial processing, cycles native HWND editors under synthetic audio, and verifies serialized state and missing-device/plugin behavior. Close SIOFx before starting the integration test. Build with `-DBUILD_TESTING=OFF` for an application without the test entry points.

For an optional muted smoke test on real ASIO hardware, run the test-enabled application from PowerShell with an installed driver’s exact name. It uses the driver’s current rate and preferred block size when available, selects its first input and output, and writes an eight-cycle callback and xrun report.

```powershell
$siofx = (Resolve-Path '.\out\build-siofx\SIOFx_artefacts\Release\SIOFx.exe').Path
& $siofx --verify-asio 'Driver name' (Join-Path $PWD 'out\asio-verification.txt') | Out-Null
Get-Content '.\out\asio-verification.txt'
```

Use `--verify-asio-stereo` to test the first stereo input and output pairs. Append a cycle count and the full path to the bundled test effect to stress the hardware with three VST3 instances. The test cycles a native editor while audio is running and reports the maximum host callback duration and budget overruns.

For physical routing verification, feed a known test signal into the selected input and measure the selected and unselected outputs using an external analyzer. Check unity with no plugins, then add a unity mono effect and repeat. Repeat at the target sample rates and block sizes and observe driver xruns while opening and closing the intended plugin editors. The app’s timing readout measures host callback processing. It displays time spent moving float buffers, running effects, and the percentage of the nominal ASIO time budget.

## Dependency licensing

The local build uses the open-source licensing options for JUCE and the bundled ASIO SDK. JUCE offers an AGPLv3 option, the bundled ASIO SDK offers GPLv3, and the bundled VST3 SDK is MIT-licensed. Review the license terms and redistributables before distributing a binary. [JUCE license](https://github.com/juce-framework/JUCE/blob/8.0.18-security/LICENSE.md) · [ASIO SDK license](https://github.com/juce-framework/JUCE/blob/8.0.18-security/modules/juce_audio_devices/native/asio/LICENSE.txt) · [Steinberg VST3 SDK](https://www.steinberg.net/developers/vstsdk/)
