# Linux x86-64 AppImage

The release uses Clang 23.1.5 with the Debian 12 x86-64 headers, C++ runtime and linker. Build both executables with the `linux-x64-game` options, Wayland and FSR enabled. Use a generic x86-64 CPU target. Shader compilation uses DXC, glslc and spirv-val with the target versions specified in `cmake/vulkan.cmake`.

For v0.1.0 the Vulkan headers and loader are 1.4.363. Build the loader with its system configuration paths under `/etc` and `/usr/share` so it can discover the user's GPU drivers. Build PIC `SPIRV-Tools-static` from the `vulkan-sdk-1.4.363.0` tag with its matching SPIRV-Headers revision. Configure the game with `SPIRV_TOOLS_LIBRARY` pointing to that archive, `OPENSSL_USE_STATIC_LIBS=TRUE` and `CMAKE_SHARED_LINKER_FLAGS=-Wl,--exclude-libs,ALL`. This keeps the FSR bridge's private libraries out of the host driver's symbol resolution.

1. Run the build and CTest. Install into an empty staging directory with `cmake --install BUILD --strip --prefix PREFIX`.
2. Copy the loader's `libvulkan.so.1` symlink and its target into `PREFIX/lib/gt3pc`. Include the loader, Vulkan-Headers, SPIRV-Tools, SPIRV-Headers, GLM, OpenSSL and AppImage runtime notices under `PREFIX/share/doc/gt3pc/licences/native`. CMake installs the game resources, FSR provider and its notices, SDL and FFmpeg. Strip the staged ELF shared objects and omit build-only pkg-config files.
3. Run `packaging/appimage/package.sh PREFIX APPIMAGETOOL RUNTIME-X86_64 OUTPUT.AppImage`. It uses ImageMagick and the official x86-64 appimagetool and type 2 runtime. Keep the exact FFmpeg source archive from `cmake/linux-dependencies.cmake` alongside the binary download.
4. From fresh XDG directories, run the packaged `--video-info` and `--renderer-test`, register a disc with `--disc`, then run `--test-replay demo/AT010001_p` on PAL. Confirm the game returns zero and the Vulkan log reports the expected output. Run the same probes after downloading the published asset.
