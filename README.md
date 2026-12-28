# Shardfield

A granular multi-effect: grains (pitch, reverse, freeze) > low-pass > drive > delay > reverb.

## Install on your Mac
1. Install CMake: the macOS .dmg from https://cmake.org/download/, dragged into Applications.
2. Unzip this folder. Open Terminal, type `bash ` (with a space), drag `build_mac.command`
   into the window and press Return. If it asks to install Apple's developer tools, accept,
   wait, and run it again. The first build downloads JUCE and takes several minutes.
3. In FL Studio: Options > Manage plugins > Find installed plugins.
4. Add Shardfield to a mixer effect slot and send audio through it.

If the build asks for full Xcode, install it from the App Store, open it once, and retry.

## Playing with it
- Freeze holds the last few seconds so you can stretch and mangle them.
- Pitch at +12 or -12 gives octaves. Reverse sets how often grains play backwards.
- Grain Mix at 0 bypasses the grains, leaving a plain filter/drive/delay/reverb.

JUCE has its own license (https://juce.com); check it before you sell or share the plugin.
