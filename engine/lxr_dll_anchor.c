// MSVC-compiled anchor object for the engine DLL.
//
// All engine objects come from zig cc (external COFF objects). Linking those
// alone into a DLL does not pull in the MSVC C runtime / DLL entry point, so
// this tiny translation unit gives the linker a normal MSVC C object and the
// default CRT libraries.
int lxr_dll_anchor (void)
{
    return 0;
}
