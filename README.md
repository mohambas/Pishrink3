# Pishrink Native for Windows

Pishrink Native is a Windows application for shrinking Raspberry Pi / Linux raw disk images **without WSL and without a virtual machine**.

> Status: v0.1 MVP. Keep the original image and boot-test every shrunk image before relying on it.

## What v0.1 does

- Native Win32 GUI: `PishrinkNative.exe`
- CLI for automation and CI: `PishrinkNative.Cli.exe`
- Parses MBR and GPT partition tables directly from the `.img`
- Detects ext2/3/4 by the on-disk superblock
- Requires the ext filesystem being shrunk to be the final partition
- Never modifies the source image; all changes happen on an output copy
- Runs `e2fsck` before shrinking and verifies the filesystem again afterwards
- Uses `resize2fs` to shrink ext2/3/4 safely
- Shrinks the partition table and truncates the raw image
- Rebuilds the GPT backup partition table/header and CRC32 when GPT is used
- Deletes a failed output image instead of leaving a result that looks successful

## No WSL / VM

Windows has no built-in ext4 shrinking API. Pishrink Native therefore uses Windows-executable `e2fsprogs` utilities as a filesystem backend. It does **not** invoke WSL, Hyper-V, Docker, a Linux kernel, or a VM.

On the first shrink, if the backend is absent, the application downloads the official Cygwin installer and installs the `e2fsprogs` package into a private per-user directory under:

```text
%LOCALAPPDATA%\PishrinkNative\
```

The backend is cached for subsequent runs. An internet connection is therefore normally required only for the first backend installation. The application binaries themselves do not redistribute Cygwin or e2fsprogs.

You can also pass a custom backend directory containing `e2fsck.exe`, `resize2fs.exe`, `cygwin1.dll`, and their required Cygwin DLLs.

## Important limitations

### No automatic first-boot expansion yet

v0.1 does **not** inject a first-boot auto-expand service. The output image is smaller and valid, but after flashing it to a larger SD/eMMC device the root partition/filesystem must be expanded separately. This is planned for a later milestone.

### MBR extended/logical partitions

Extended/logical MBR layouts are rejected rather than edited unsafely in v0.1. Standard Raspberry Pi images with a primary FAT boot partition followed by a primary ext root partition are supported.

### Backend compatibility

The filesystem operation is delegated to the installed `e2fsprogs` backend. If that backend does not understand a filesystem feature used by a newer image, Pishrink Native stops and removes the failed output rather than forcing the operation.

## Build on Windows

Requirements:

- Windows 10/11 x64
- Visual Studio 2022 with Desktop development with C++
- CMake 3.20+

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Outputs:

```text
build\Release\PishrinkNative.exe
build\Release\PishrinkNative.Cli.exe
```

## CLI

Inspect an image without modifying it:

```powershell
PishrinkNative.Cli.exe inspect image.img
```

Shrink an image using the automatically managed backend:

```powershell
PishrinkNative.Cli.exe shrink input.img output-shrunk.img
```

Use a custom backend directory:

```powershell
PishrinkNative.Cli.exe shrink input.img output-shrunk.img C:\path\to\cygwin\bin
```

## Safety model

1. Inspect the input image and reject unsupported layouts.
2. Copy the complete source image to the requested output path.
3. Extract only the root ext partition from the output copy.
4. Run filesystem checks and shrink the extracted filesystem.
5. Write the resized filesystem into the output copy.
6. Shrink MBR/GPT metadata and truncate the output image.
7. Re-read the completed image, extract its final root partition, and run a final `e2fsck` verification.
8. If any step fails, delete the output image unless temporary files were explicitly requested for debugging.

The source image is never modified.

## License

Pishrink Native is licensed under the MIT License. Third-party filesystem tools keep their own licenses; see `THIRD_PARTY_NOTICES.md`.
