// The test program's entry point. Every other file in tests/ just adds TEST_CASEs.
#define DOCTEST_CONFIG_IMPLEMENT
#include "doctest.h"

#include <windows.h>

#include <objbase.h>

int main(int argc, char** argv) {
    // The PNG tests go through Windows' codecs, which need COM.
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    doctest::Context context(argc, argv);
    const int result = context.run();
    if (SUCCEEDED(com)) CoUninitialize();
    return result;
}
