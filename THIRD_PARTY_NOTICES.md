# Third-party notices

Pishrink Native itself is licensed under the MIT License.

Pishrink Native does not bundle or redistribute Cygwin or e2fsprogs binaries in its normal application artifact. When the filesystem backend is missing, the program downloads the official Cygwin installer and asks it to install the `e2fsprogs` package into a private per-user directory. Those downloaded components remain subject to their respective upstream licenses.

- e2fsprogs upstream: https://github.com/tytso/e2fsprogs
- Cygwin: https://cygwin.com/

`resize2fs`, `e2fsck`, the Cygwin runtime, and their dependencies are separate third-party programs and are not linked into Pishrink Native.

If you create a custom offline distribution that bundles these third-party binaries, you are responsible for satisfying the applicable license and source-availability obligations for the exact binaries you redistribute.
