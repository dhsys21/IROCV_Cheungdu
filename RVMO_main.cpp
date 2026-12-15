//---------------------------------------------------------------------------

#include <vcl.h>
#pragma hdrstop

#include "RVMO_main.h"
#include "FormMeasureInfo.h"

//---------------------------------------------------------------------------
#pragma package(smart_init)
#pragma link "AdvSmoothButton"
#pragma link "AdvSmoothPanel"
#pragma link "AdvSmoothButton"
#pragma link "AdvSmoothPanel"
#pragma resource "*.dfm"
TBaseForm *BaseForm;
// 2026-12-15 로그 삭제 시작 기준 180일 -> 90일. 매일 07:00에 같은 기준으로 재시작.
static const int LogRetentionDays = 90;
//---------------------------------------------------------------------------
__fastcall TBaseForm::TBaseForm(TComponent* Owner)
	: TForm(Owner)
{
	ErrorCount = 0;
	FormCnt = 1;
    nForm[0] = NULL; // 단계 폼 생성 전에 시계 타이머가 실행될 수 있다.
	DeleteDay = LogRetentionDays;
	rem_date = Now();
	this->Left = 2;
	this->Top = 0;
	this->Width = 1920;

	statusImage[0] = Image1;
	statusImage[1] = Image2;
	statusImage[2] = Image3;
	statusImage[3] = Image4;
	statusImage[4] = Image5;
	statusImage[5] = Image6;
	statusImage[6] = Image7;
	statusImage[7] = Image8;
	statusImage[8] = Image9;
	statusImage[9] = Image10;
	statusImage[10] =Image11;

}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::FormCreate(TObject *Sender)
{
#ifdef _DEBUG
    Caption = UnicodeString(L"[DEBUG] ") + Caption;
#else
	if(!DirectoryExists(UnicodeString(APP_PATH)))MkDir(UnicodeString(APP_PATH));
	if(!DirectoryExists(UnicodeString(BIN_PATH)))MkDir(UnicodeString(BIN_PATH));
	if(!DirectoryExists(UnicodeString(MSA_PATH)))MkDir(UnicodeString(MSA_PATH));
	if(!DirectoryExists(UnicodeString(DATA_PATH)))MkDir(UnicodeString(DATA_PATH));

	if(!DirectoryExists(UnicodeString(LOG_PATH)))MkDir(UnicodeString(LOG_PATH));
#endif
}
//---------------------------------------------------------------------------

void __fastcall TBaseForm::FormShow(TObject *Sender)
{
	MakePanel();
	this->ReadDefaultOffset();

	Form_Error->Parent = this;
	Form_Error->Position = poDesigned;

	nPLCDisconnectTime = 0;

    Form_Language->LanguageChange(0);
}
//---------------------------------------------------------------------------

void __fastcall TBaseForm::MakePanel()
{
	int nx, ny;
	nx = 3;
	ny = 85;

	for(int i = 0; i < FormCnt;){
		nForm[i] = new TTotalForm(Owner);
		nForm[i]->Parent = this;
		nForm[i]->Left = nx;
		nForm[i]->Top = ny;
		nForm[i]->Position = poDesigned;
		nForm[i]->lblTitle->Caption = UiText("STAGE" + IntToStr(i + 1));
		nForm[i]->Tag = i;
		nForm[i]->Visible = true; 		// WM_SHOW 이벤트 발생

		i += 1;
        if(i > 0) nx += (nForm[i-1]->Width + 1);
	}

}

void __fastcall TBaseForm::FormClose(TObject *Sender, TCloseAction &Action)
{
	for(int i=0; i<FormCnt ;++i){
        nForm[i]->WriteRemeasureInfo();
		nForm[i]->Close();
	}
}
//---------------------------------------------------------------------------




static void UpdateConnectionIndicator(TAdvSmoothPanel *panel, bool connected,
    TColor onColor, TColor offColor, const AnsiString &name)
{
    TColor color = connected ? onColor : offColor;
    panel->Fill->Color = color;
    panel->Fill->ColorMirror = color;
    panel->Fill->ColorMirrorTo = color;
    panel->Fill->ColorTo = color;
    panel->Caption->Text = name + (connected ? " ON" : " OFF");
}

void __fastcall TBaseForm::ClockTimerTimer(TObject *Sender)
{
    const bool plcConnected = Mod_PLC &&
        Mod_PLC->ClientSocket_PC->Active && Mod_PLC->ClientSocket_PC->Socket &&
        Mod_PLC->ClientSocket_PC->Socket->Connected &&
        Mod_PLC->ClientSocket_PLC->Active && Mod_PLC->ClientSocket_PLC->Socket &&
        Mod_PLC->ClientSocket_PLC->Socket->Connected;
    const bool equipmentConnected = nForm[0] && nForm[0]->Client->Active &&
        nForm[0]->Client->Socket && nForm[0]->Client->Socket->Connected;
    UpdateConnectionIndicator(AdvSmoothPanel_PLC, plcConnected, pon->Color, poff->Color, "PLC");
    UpdateConnectionIndicator(AdvSmoothPanel_IROCV, equipmentConnected, pon->Color, poff->Color, "IR/OCV");

	if(Now().FormatString("hhnn") == "0700") {
		DeleteDay = LogRetentionDays;
	}
}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::IncErrorCount()
{
	ErrorCount += 1;
	if(ErrorCount == 1){
        // 2026-12-15 현장 알람은 PLC 신호로 처리. 선택 사양인 PC 알람음의 한글 경로 지원.
        const UnicodeString path = UnicodeString(BIN_PATH) + L"Alarm.wav";
        ::PlaySoundW(path.c_str(), NULL, SND_FILENAME | SND_ASYNC | SND_LOOP);
	}
}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::DecErrorCount()
{
	ErrorCount = 0;
	::PlaySoundW(NULL, NULL, 0);
}
//---------------------------------------------------------------------------
bool __fastcall TBaseForm::DeleteLogFolder(TDateTime day)
{
    // 2026-12-15 현재 설비의 Log 바로 아래 90일 이상 지난 날짜 폴더만 삭제한다.
    if (day > Now() - LogRetentionDays) return false;
    const UnicodeString root = ExcludeTrailingPathDelimiter(UnicodeString(LOG_PATH));
    const DWORD rootAttr = ::GetFileAttributesW(root.c_str());
    if (rootAttr == INVALID_FILE_ATTRIBUTES || (rootAttr & FILE_ATTRIBUTE_REPARSE_POINT))
        return false;

    UnicodeString folder = UnicodeString(LOG_PATH) + day.FormatString("yyyymmdd");
    const DWORD attr = ::GetFileAttributesW(folder.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY) ||
        (attr & FILE_ATTRIBUTE_REPARSE_POINT)) return false;

    // SHFileOperationW의 경로 목록은 문자열 끝의 NUL 외에 NUL 하나가 더 필요하다.
    folder.SetLength(folder.Length() + 1);
    folder[folder.Length()] = L'\0';
    SHFILEOPSTRUCTW op = {0};
    op.hwnd = this->WindowHandle;
    op.wFunc = FO_DELETE;
    op.pFrom = folder.c_str();
    op.fFlags = FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    return ::SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted;
}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::FileDeleteTimerTimer(TObject *Sender)
{
    // 기존 5분 주기로 하루씩 과거로 이동한다.
    DeleteLogFolder(Now() - DeleteDay);
    ++DeleteDay;
}
//---------------------------------------------------------------------------


void __fastcall TBaseForm::AdvSmoothButton1Click(TObject *Sender)
{
	DecErrorCount();
}
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
void __fastcall TBaseForm::ReadDefaultOffset()
{
	TIniFile *ini;
	ini = new TIniFile(UnicodeString(BIN_PATH) + "DefaultOff.cali");

	for(int index=0; index<FormCnt; ++index){
		DefaultOffset[index] = ini->ReadFloat("DEFAULT OFFSET", "STAGE"+IntToStr(index+1), 0.0);
		DefaultLowOffset[index] = ini->ReadFloat("DEFAULT LOW OFFSET", "STAGE"+IntToStr(index+1), 0.0);
	}

	if(FileExists(UnicodeString(BIN_PATH) + "DefaultOff.cali") == false){
		WriteDefaultOffset();
	}

	delete ini;
}
void __fastcall TBaseForm::WriteDefaultOffset()
{
	TIniFile *ini;
	ini = new TIniFile(UnicodeString(BIN_PATH) + "DefaultOff.cali");

	for(int index=0; index<FormCnt; ++index){
		ini->WriteFloat("DEFAULT OFFSET", "STAGE"+IntToStr(index+1), DefaultOffset[index]);
		ini->WriteFloat("DEFAULT LOW OFFSET", "STAGE"+IntToStr(index+1), DefaultLowOffset[index]);
	}

	delete ini;
}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::WriteTrayLog(AnsiString msg)
{
	AnsiString str;
	UnicodeString dir;
	int file_handle;

	dir = UnicodeString(LOG_PATH) + Now().FormatString("yyyymmdd") + "\\";
	ForceDirectories(dir);

	const UnicodeString logFile = dir + "CELL_" + Now().FormatString("yymmdd-hh") + ".log";

	if(FileExists(logFile))
		file_handle = FileOpen(logFile, fmOpenWrite);
	else{
		file_handle = FileCreate(logFile);
	}

	FileSeek(file_handle, 0, 2);

	str = Now().FormatString("yyyy-mm-dd hh:nn:ss> ") + msg + "\n";
	FileWrite(file_handle, str.c_str(), str.Length());

	FileClose(file_handle);
}
//---------------------------------------------------------------------------

void __fastcall TBaseForm::advPLCInterfaceShowClick(TObject *Sender)
{
	Form_PLCInterface->Position = poDesigned;
	Form_PLCInterface->Left = 5;
	Form_PLCInterface->Top = 85;
	Form_PLCInterface->Visible = true;
    Form_PLCInterface->WindowState = wsNormal;
    Form_PLCInterface->BringToFront();
}
//---------------------------------------------------------------------------
double __fastcall TBaseForm::Round(double val, int num)
{
    double factor = std::pow(10.0, num);  // 자리수에 따라 배율 변경
    return std::floor(val * factor + 0.5) / factor;
}

int __fastcall TBaseForm::StringToInt(UnicodeString str, int def)
{
	int iVal;
	if(TryStrToInt(str, iVal) == true) return iVal;
	else return def;
}
//---------------------------------------------------------------------------
double __fastcall TBaseForm::StringToDouble(UnicodeString str, double def)
{
	double dVal;
	if(TryStrToFloat(str, dVal) == true) return dVal;
	else return def;
}
//---------------------------------------------------------------------------
vector<int> __fastcall TBaseForm::StringToVector(UnicodeString str)
{
	vector<int> numbers;

	int start = 1, end = 0;
	while((end = str.Pos(",")) > 0)
	{
		UnicodeString temp = str.SubString(start, end - start);
		numbers.push_back(temp.ToIntDef(0));
		str.Delete(start, end);
	}
	numbers.push_back(str.SubString(start, str.Length() - start + 1).ToIntDef(0));

    return numbers;
}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::btnInitClick(TObject *Sender)
{
    nForm[0]->InitializeInspection();
}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::FormCloseQuery(TObject *Sender, bool &CanClose)
{
	if (MessageDlg("Close the form?", mtConfirmation, TMsgDlgButtons() << mbOK << mbCancel,1) == mrOk){
		pPassword->Visible = !pPassword->Visible;
        pPassword->BringToFront();
	}
	CanClose = false;
}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::PasswordBtnClick(TObject *Sender)
{
    if(PassEdit->Text == "0000"){
		Application->Terminate();
	}
	else{
		MessageBox(Handle, UiText(L"Are you sure you’re spelling your password correctly?").c_str(), UiText(L"ERROR").c_str(), MB_OK|MB_ICONERROR);
	}
}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::cancelBtn2Click(TObject *Sender)
{
    pPassword->Visible = false;
}
//---------------------------------------------------------------------------

void __fastcall TBaseForm::PassEditKeyPress(TObject *Sender, System::WideChar &Key)
{
    if(Key == VK_RETURN){
		PasswordBtnClick(Sender);
	}
}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::rbKoreanClick(TObject *Sender)
{
    TRadioButton *rbt = (TRadioButton *)Sender;
	if(rbt->Checked)
	{
		Form_Language->LanguageChange(rbt->Tag);
	}
}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::pstepInfo1Click(TObject *Sender)
{
    Form_Language->Visible = !Form_Language->Visible;

    Form_Language->Position = poDesigned;
	Form_Language->Left = 200;
	Form_Language->Top = 85;
}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::btnViewLogClick(TObject *Sender)
{
    OpenFolder(LOG_PATH);
}
//---------------------------------------------------------------------------

void __fastcall TBaseForm::btnViewDataClick(TObject *Sender)
{
    OpenFolder(DATA_PATH);
}
//---------------------------------------------------------------------------
void __fastcall TBaseForm::OpenFolder(UnicodeString path)
{
	 ::ShellExecuteW(NULL, L"open", path.c_str(), NULL, NULL, SW_SHOW);
}
//---------------------------------------------------------------------------



