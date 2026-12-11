#if defined (_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <iostream>

int wmain (const int argumentCount, wchar_t** arguments)
{
    if (argumentCount != 2)
    {
        std::cerr << "Expected the path to the VST3 module.\n";
        return 2;
    }

    const auto module = LoadLibraryW (arguments[1]);
    if (module == nullptr)
    {
        std::cerr << "LoadLibraryW failed with Windows error " << GetLastError() << ".\n";
        return 3;
    }

    const auto factory = GetProcAddress (module, "GetPluginFactory");
    if (factory == nullptr)
    {
        std::cerr << "The module does not export GetPluginFactory.\n";
        FreeLibrary (module);
        return 4;
    }

    FreeLibrary (module);
    return 0;
}
#else
#include <dlfcn.h>

#include <iostream>

int main (const int argumentCount, char** arguments)
{
    if (argumentCount != 2)
    {
        std::cerr << "Expected the path to the VST3 module.\n";
        return 2;
    }

    const auto module = dlopen (arguments[1], RTLD_NOW | RTLD_LOCAL);
    if (module == nullptr)
    {
        std::cerr << "dlopen failed: " << dlerror() << ".\n";
        return 3;
    }

    for (const auto* name : { "GetPluginFactory", "bundleEntry", "bundleExit" })
    {
        if (dlsym (module, name) == nullptr)
        {
            std::cerr << "The module does not export " << name << ".\n";
            return 4;
        }
    }
    return 0;
}
#endif
