# Offline only. Run the actual path, mapping and dated-log methods in a fresh test site.
param([string]$Bds = 'C:\Program Files (x86)\Embarcadero\Studio\18.0')
$ErrorActionPreference = 'Stop'
$enc = [Text.Encoding]::GetEncoding(949)
$pre = Test-Path -LiteralPath (Join-Path $PSScriptRoot 'PreCharger.cpp')
$app = if ($pre) { 'PreCharger' } else { 'IROCV' }
function Read-Method([string]$file, [string]$pattern) {
    $source = [IO.File]::ReadAllText((Join-Path $PSScriptRoot $file), $enc)
    $match = [regex]::Match($source, '(?ms)^' + $pattern + '.*?^\}')
    if (!$match.Success) { throw "Missing method $pattern in $file" }
    return $match.Value
}
$init = Read-Method "$app.cpp" 'static void InitializeDebugRuntime\('
$cleanup = Read-Method 'RVMO_main.cpp' 'bool __fastcall TBaseForm::DeleteLogFolder\('
$mapping = Read-Method 'Stage_log.cpp' 'void __fastcall TTotalForm::ReadChannelMapping\('
$main = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'RVMO_main.cpp'), $enc)
$retention = [regex]::Match($main, 'static const int LogRetentionDays = \d+;').Value
$code = @'
#include <vcl.h>
#include <shellapi.h>
#include <stdio.h>
#include "DEFINE.h"

#define CHECK(test) do { if (!(test)) { printf("FAIL line %d: %s\n",__LINE__,#test); return 1; } } while(0)
#ifdef _DEBUG
@INIT@
@RETENTION@
struct TBaseForm {
    HWND WindowHandle;
    bool __fastcall DeleteLogFolder(TDateTime day);
};
@CLEANUP@
struct TTotalForm {
    int chMap[MAXCHANNEL+1], chReverseMap[MAXCHANNEL+1];
    void __fastcall ReadChannelMapping();
};
@MAPPING@
#endif

int main(int argc, char **argv)
{
    try {
#ifdef _DEBUG
        CHECK(Vcl::Forms::Application != NULL);
        if (argc == 1) {
            try { RuntimePath::GetSiteRoot(); }
            catch (Exception &) { return 0; }
            return 1;
        }
        // The harness starts in a separate working directory, outside the test site.
        const UnicodeString site = GetEnvironmentVariable(L"TEST_RUNTIME_SITE");
        CHECK(site.Pos(L"\\rt-") > 0);
        CHECK(!site.IsEmpty() && RuntimePath::GetSiteRoot() == site);
        CHECK(APP_PATH == site + L"08.Runtime\\@KEY@\\");
        CHECK(LOG_PATH == site + L"08.Runtime\\@KEY@\\Log\\");
        InitializeDebugRuntime();
        CHECK(DirectoryExists(BIN_PATH) && DirectoryExists(LOG_PATH));
        CHECK(DirectoryExists(DATA_PATH) && DirectoryExists(TRAY_PATH));
#ifdef MSA_PATH
        CHECK(DirectoryExists(MSA_PATH) && DirectoryExists(NG_PATH));
#endif
        CHECK(!FileExists(BIN_PATH + L"RemeasureInfo.inf"));
        if (argv[1][0] == '4') {
            TTotalForm stage;
            stage.ReadChannelMapping();
            CHECK(stage.chMap[1] == MAXCHANNEL && stage.chMap[MAXCHANNEL] == 1);
        }
        if (argv[1][0] == '1') {
            CHECK(!FileExists(BIN_PATH + L"SystemInfo_0.inf"));
            CHECK(!FileExists(BIN_PATH + L"mapping.csv"));
            TTotalForm stage;
            stage.ReadChannelMapping();
            CHECK(FileExists(BIN_PATH + L"mapping.csv"));
            CHECK(stage.chMap[1] == 1 && stage.chMap[MAXCHANNEL] == MAXCHANNEL);
            CHECK(LogRetentionDays == 90);
            TBaseForm form = {0};
            const TDateTime now = Now();
            for (int n = 89; n <= 91; ++n) {
                TDateTime dt = now - n;
                const UnicodeString dir = LOG_PATH + dt.FormatString("yyyymmdd");
                CHECK(!DirectoryExists(dir) && ForceDirectories(dir));
                const int h = FileCreate(dir + L"\\test.log");
                CHECK(h >= 0);
                FileClose(h);
                CHECK(form.DeleteLogFolder(dt) == (n >= 90));
                CHECK(DirectoryExists(dir) == (n == 89));
            }
        }
#else
        CHECK(UnicodeString(APP_PATH) == L"D:\\@APP@_EVE\\");
        CHECK(UnicodeString(BIN_PATH) == L"D:\\@APP@_EVE\\Bin\\");
        CHECK(UnicodeString(LOG_PATH) == L"D:\\@APP@_EVE\\Log\\");
#endif
        return 0;
    }
    catch (Exception &e) { printf("Exception: %s\n",AnsiString(e.Message).c_str()); return 2; }
    catch (...) { return 3; }
}
'@
$key = $app.ToUpperInvariant()
$code = $code.Replace('@INIT@',$init).Replace('@CLEANUP@',$cleanup).Replace('@MAPPING@',$mapping).Replace('@RETENTION@',$retention).Replace('@KEY@',$key).Replace('@APP@',$app)
$work = Join-Path ([IO.Path]::GetTempPath()) ('rt-' + [Guid]::NewGuid().ToString('N').Substring(0,12))
$site = Join-Path $work '한글 site'
$exeDir = Join-Path $site '02.Program\test\Win32\Debug'
$bin = Join-Path $site "08.Runtime\$key\Bin"
$src = Join-Path $site "05.Setting\$key"
[IO.Directory]::CreateDirectory($exeDir) | Out-Null
[IO.Directory]::CreateDirectory($src) | Out-Null
[IO.File]::WriteAllText((Join-Path $work 'Paths.cpp'),$code,$enc)
$prev = $env:TEST_RUNTIME_SITE
Push-Location $work
try {
    $env:TEST_RUNTIME_SITE = $site + '\'
    foreach ($mode in 'Debug','Release') {
        $define = if ($mode -eq 'Debug') {'-D_DEBUG'} else {'-DNDEBUG'}
        & "$Bds\bin\bcc32.exe" '-tM' '-tV' '-tC' '-DUNICODE;_UNICODE' $define "-I$PSScriptRoot;$Bds\include;$Bds\include\windows\rtl;$Bds\include\windows\vcl" "-L$Bds\lib\win32\release" "-e$mode.exe" Paths.cpp vcl.lib rtl.lib
        if ($LASTEXITCODE) { throw "$mode compile failed" }
    }
    & .\Release.exe
    if ($LASTEXITCODE) { throw 'Release paths changed' }
    $test = Join-Path $exeDir 'Probe.exe'
    Copy-Item -LiteralPath .\Debug.exe -Destination $test
    & $test
    if ($LASTEXITCODE) { throw "Missing site marker not handled $LASTEXITCODE" }
    [IO.Directory]::CreateDirectory((Join-Path $site '01.Document')) | Out-Null
    & $test 1
    if ($LASTEXITCODE) { throw 'Empty-settings, mapping or cleanup check failed' }
    $map = Join-Path $bin 'mapping.csv'
    $original = (Get-FileHash -LiteralPath $map).Hash
    $extra = if ($pre) {'graph.ini'} else {'DefaultOff.cali'}
    foreach ($name in 'mapping.csv','SystemInfo_0.inf','RemeasureInfo.inf',$extra) {
        [IO.File]::WriteAllText((Join-Path $src $name),'seed')
    }
    & $test 2
    if ($LASTEXITCODE -or (Get-FileHash -LiteralPath $map).Hash -ne $original) { throw 'Mapping overwritten' }
    $config = Join-Path $bin 'SystemInfo_0.inf'
    if ([IO.File]::ReadAllText($config) -ne 'seed' -or [IO.File]::ReadAllText((Join-Path $bin $extra)) -ne 'seed') { throw 'Initial copy failed' }
    [IO.File]::WriteAllText($config,'local')
    & $test 3
    if ($LASTEXITCODE -or [IO.File]::ReadAllText($config) -ne 'local' -or [IO.File]::ReadAllText((Join-Path $src 'SystemInfo_0.inf')) -ne 'seed') { throw 'Settings overwritten' }
    $second = Join-Path $work '두번째 site'
    $secondDir = Join-Path $second '02.Program'
    $secondSrc = Join-Path $second "05.Setting\$key"
    [IO.Directory]::CreateDirectory($secondDir) | Out-Null
    [IO.Directory]::CreateDirectory((Join-Path $second '01.Document')) | Out-Null
    [IO.Directory]::CreateDirectory($secondSrc) | Out-Null
    $secondExe = Join-Path $secondDir 'Probe.exe'
    Copy-Item -LiteralPath .\Debug.exe -Destination $secondExe
    $lines = [IO.File]::ReadAllLines($map)
    $lines[1] = '1,' + ($lines.Length - 1)
    $lines[$lines.Length - 1] = ($lines.Length - 1).ToString() + ',1'
    [IO.File]::WriteAllLines((Join-Path $secondSrc 'mapping.csv'),$lines)
    $env:TEST_RUNTIME_SITE = $second + '\'
    & $secondExe 4
    if ($LASTEXITCODE -or (Get-FileHash -LiteralPath $map).Hash -ne $original) { throw 'Second site mapping failed' }
    Write-Output "PASS: $app Release paths, site detection, Unicode folders, empty settings, default mapping, optional copy, no overwrite, counter exclusion and 89/90/91-day cleanup."
} finally {
    $env:TEST_RUNTIME_SITE = $prev
    Pop-Location
}
