# Adaptor query interfaces

The adaptor currently publishes no query interface. Its build generates an
empty manifest and registration unit using the tools installed by dali-core.
Ubuntu and GBS use the same CMake path.

To add an interface:

1. Put its tagged declaration in `dali/public-api/interfaces/*.h`. Add the header
   to `public_api_interface_header_files` in `dali/public-api/file.list`. Use public
   pure virtual methods, a protected non-virtual destructor, Doxygen and the
   public API version marker. Include the corresponding `.generated.h` after
   the declaration, guarded by `DALI_QUERY_INTERFACE_GENERATOR`.
2. Implement it in a BaseHandle-owned internal/integration implementation. Add its implementation header to
   `dali/query-interface-headers.list`, relative to the repository root. No CMake
   edit, UUID or cast map is required.

Development builds use the current core manifest. For release validation,
the generator accepts the previous published adaptor manifest for the same
target via `--baseline`. A scan rejects changes to published contracts and
IDs or their removal. Keep running the platform ABI checks as well.

With scan inputs, CMake looks for Python 3.9+ and matching Python
bindings and libclang 10+. If unavailable, the build warns and emits an
empty manifest without registrations. Install the tools in the build root,
then reconfigure and rebuild. Use `-DDALI_QUERY_INTERFACE_REQUIRED=ON`
to require the scanner. On Tizen 10 and later, the RPM spec requests
the build dependencies and sets this option by default. On earlier
releases, add `--define '_with_query_interface_scan 1'` to `gbs build`
once the matching packages are available.

CMake reads the public declaration list and the implementation header list.
It installs public declarations, generated headers and
`share/dali3-adaptor/query-interfaces.json` in both shared and static builds.
The shared library links generated provider registrations. With `STATIC=ON`,
the archive omits that registration unit and provides interface metadata for
downstream builds.
Downstream builds obtain the manifest from the `query_interface_manifest`
pkg-config variable or `dali3-adaptor_QUERY_INTERFACE_MANIFEST` CMake variable.

The implementation must be retained by the queried BaseHandle. The generator
accepts implementations derived from BaseObject or CustomActorImpl. Generated
registrations require a shared library, RTTI, and a GCC/Clang or MSVC target.
No factory or TypeRegistry registration is needed. Do not unload a provider
module while its objects, interface wrappers or queries remain alive.
