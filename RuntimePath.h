#ifndef RuntimePathH
#define RuntimePathH

#ifdef _DEBUG
#include <System.SysUtils.hpp>
#include <Vcl.Forms.hpp>
#include <Windows.h>

namespace RuntimePath
{
    using System::UnicodeString;

    // Start at the executable, never at the process working directory.
    inline UnicodeString FindSiteRoot(const UnicodeString &exe)
    {
        using namespace System::Sysutils;
        UnicodeString dir = ExtractFileDir(exe);
        while (!dir.IsEmpty())
        {
            const UnicodeString base = IncludeTrailingPathDelimiter(dir);
            if (DirectoryExists(base + L"01.Document") &&
                DirectoryExists(base + L"02.Program"))
                return base;

            const UnicodeString parent = ExtractFileDir(dir);
            if (parent == dir) break;
            dir = parent;
        }
        throw Exception(UnicodeString(L"Site root not found (01.Document, 02.Program).\r\n") + exe);
    }

    inline const UnicodeString &GetSiteRoot()
    {
        static const UnicodeString root = FindSiteRoot(Vcl::Forms::Application->ExeName);
        return root;
    }

    inline UnicodeString GetRuntimePath(const UnicodeString &equipment)
    {
        return GetSiteRoot() + L"08.Runtime\\" + equipment + L"\\";
    }

    inline void EnsureDirectory(const UnicodeString &path)
    {
        using namespace System::Sysutils;
        if (!DirectoryExists(path) && !ForceDirectories(path) && !DirectoryExists(path))
            throw Exception(UnicodeString(L"Cannot create runtime directory.\r\n") + path);
    }

    // All seeds are optional. Never replace a local test file or create a blank one.
    inline void CopyIfMissing(const UnicodeString &source, const UnicodeString &target)
    {
        using namespace System::Sysutils;
        if (FileExists(target) || !FileExists(source)) return;
        if (::CopyFileW(source.c_str(), target.c_str(), TRUE)) return;

        const DWORD error = ::GetLastError();
        if ((error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS) && FileExists(target))
            return;
        throw Exception(UnicodeString(L"Cannot initialize runtime file.\r\n") +
            source + L"\r\n" + target + L"\r\n" + SysErrorMessage(error));
    }

    inline void Initialize(const UnicodeString &equipment, const UnicodeString *folders,
        int folderCount, const wchar_t *const *files, int fileCount)
    {
        for (int i = 0; i < folderCount; ++i)
            EnsureDirectory(folders[i]);

        const UnicodeString source = GetSiteRoot() + L"05.Setting\\" + equipment + L"\\";
        const UnicodeString bin = GetRuntimePath(equipment) + L"Bin\\";
        for (int i = 0; i < fileCount; ++i)
            CopyIfMissing(source + files[i], bin + files[i]);
    }
}
#endif
#endif
