//---------------------------------------------------------------------------

#include <vcl.h>
#pragma hdrstop
#include <tchar.h>
#ifdef _DEBUG
#include "DEFINE.h"

static void InitializeDebugRuntime()
{
    const UnicodeString folders[] = { BIN_PATH, DATA_PATH, LOG_PATH, TRAY_PATH, MSA_PATH, NG_PATH };
    const wchar_t *const files[] = {
        L"mapping.csv", L"SystemInfo_0.inf", L"Alarm.wav",
        L"DefaultOff.cali", L"Caliboffset_0.cali"
    };
    RuntimePath::Initialize(RUNTIME_EQUIPMENT, folders, sizeof(folders) / sizeof(folders[0]),
        files, sizeof(files) / sizeof(files[0]));
}
#endif
#include "FormLanguage.h"
// Keep this entry point ASCII-only and independent of IDE-generated PCH state.
#include "RVMO_main.h"
#include "Modplc.h"
#include "FormCellIdError.h"
#include "FormError.h"
#include "FormCalibration.h"
#include "FormMeasureInfo.h"
#include "FormTotal.h"
#include "FormNgCountError.h"
#include "FormPLCInterface.h"
#include "FormRemeasure.h"
//---------------------------------------------------------------------------
USEFORM("RVMO_main.cpp", BaseForm);
USEFORM("Modplc.cpp", Mod_PLC); /* TDataModule: File Type */
USEFORM("FormCellIdError.cpp", Form_CellIdError);
USEFORM("FormError.cpp", Form_Error);
USEFORM("FormLanguage.cpp", Form_Language);
USEFORM("FormCalibration.cpp", CaliForm);
USEFORM("FormMeasureInfo.cpp", MeasureInfoForm);
USEFORM("FormTotal.cpp", TotalForm);
USEFORM("FormNgCountError.cpp", Form_NgCountError);
USEFORM("FormPLCInterface.cpp", Form_PLCInterface);
USEFORM("FormRemeasure.cpp", RemeasureForm);
//---------------------------------------------------------------------------
int WINAPI _tWinMain(HINSTANCE, HINSTANCE, LPTSTR, int)
{
	HANDLE Mutex;
	try
	{
		const char ProgMutex[] = "IROCV";

		if((Mutex = OpenMutexA(MUTEX_ALL_ACCESS, false, ProgMutex)) == NULL)
			Mutex = CreateMutexA(NULL, true, ProgMutex);
		else
		{
			ShowMessage(UiText("The program is already running."));
			return 0;
		}

		Application->Initialize();
#ifdef _DEBUG
        InitializeDebugRuntime();
#endif
		Application->CreateForm(__classid(TBaseForm), &BaseForm);
		Application->CreateForm(__classid(TMeasureInfoForm), &MeasureInfoForm);
		Application->CreateForm(__classid(TRemeasureForm), &RemeasureForm);
		Application->CreateForm(__classid(TForm_PLCInterface), &Form_PLCInterface);
		Application->CreateForm(__classid(TMod_PLC), &Mod_PLC);
		Application->CreateForm(__classid(TCaliForm), &CaliForm);
		Application->CreateForm(__classid(TForm_Error), &Form_Error);
		Application->CreateForm(__classid(TForm_Language), &Form_Language);
		Application->CreateForm(__classid(TForm_NgCountError), &Form_NgCountError);
		Application->CreateForm(__classid(TForm_CellIdError), &Form_CellIdError);
		Application->Run();
	}
	catch (Exception &exception)
	{
		Application->ShowException(&exception);
	}
	catch (...)
	{
		try
		{
			throw Exception("");
		}
		catch (Exception &exception)
		{
			Application->ShowException(&exception);
		}
	}
	ReleaseMutex(Mutex);
	return 0;
}
//---------------------------------------------------------------------------
