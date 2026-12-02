// [자동 검사 단계 판단] PLC/VCL에 의존하지 않는 단계·명령 결정 코드.
// 실제 출력: Stage_AutoInspection.cpp / RunAutoInspectionCommand

#include "AutoInspectionSequence.h"
#include <limits.h>

// PLC 신호와 검사 수량의 기본값을 초기화한다.
TAutoInspectionData::TAutoInspectionData()
    : trayIn(false), bypass(false), trayIdReady(false), cycleMode(false), skipCellSerial(false),
      cellSerialContinuousRead(false), serialComplete(false), probeClosed(false), probeOpen(false),
      autoMode(false), cellCount(0), serialCount(0), ngCount(0), ngLimit(10)
{
}

// 자동 검사 시작 단계를 TRAY IN 대기로 설정한다.
TAutoInspectionSequence::TAutoInspectionSequence() : probeRemeasureDoneCount(0), automaticProbeRemeasure(false), currentStep(STEP_WAIT_TRAY_IN), waitCount(0) {}

// 다음 단계로 변경하고 해당 단계의 대기 횟수를 0으로 초기화한다.
void TAutoInspectionSequence::SetStep(TAutoInspectionStep step)
{
    currentStep = step;
    waitCount = 0;
}

// 대기 설정을 적용하고 TRAY IN부터 시작한다. PLC 출력은 호출부에서 초기화한다.
void TAutoInspectionSequence::Initialize(const TAutoInspectionSetting &setting)
{
    sequenceSetting = setting;
    probeRemeasureDoneCount = 0;
    automaticProbeRemeasure = false;
    SetStep(STEP_WAIT_TRAY_IN);
}

// 현재 단계의 조건을 검사하여 실행할 명령 하나를 반환한다. PLC/UI를 직접 조작하지 않는다.
// PRECHARGER와 공통: 투입/ID/셀 → 모드별 시리얼 → 프로브 → 측정/결과 → 배출.
// IR/OCV 고유: 시작 지연, 닫힘 상태 재측정 및 재개폐 재측정. 충전 장비의 설정 확인 단계는 없다.
// waitCount는 유효 타이머 호출 횟수이며 설정 N이면 N+1번째 대기 호출에 제한을 넘는다.
TAutoInspectionCommand TAutoInspectionSequence::RunAutoStep(const TAutoInspectionData &data)
{
    switch(currentStep)
    {
        case STEP_WAIT_TRAY_IN:
            // 1. 투입 대기. BYPASS는 측정을 생략하고, 정상 투입은 트레이별 재측정 횟수를 초기화한다.
            if(!data.trayIn) return CMD_NONE;
            // 공운전모드: 트레이 투입 시 이번 트레이의 경로를 결정한다.
            if(data.cycleMode)
            {
                SetStep(STEP_CYCLE_WAIT_PROBE_CLOSE);
                return CMD_CYCLE_PROBE_CLOSE;
            }
            if(data.bypass)
            {
                SetStep(STEP_WAIT_TRAY_OUT);
                return CMD_BYPASS_TRAY_OUT;
            }
            probeRemeasureDoneCount = 0;
            automaticProbeRemeasure = false;
            SetStep(STEP_READ_TRAY_ID);
            return CMD_TRAY_IN;

        // 공운전모드: 시리얼, 측정/충전, 결과 처리 없이 PLC 위치 확인으로 진행한다.
        case STEP_CYCLE_WAIT_PROBE_CLOSE:
            if(!data.trayIn || !data.probeClosed) return CMD_NONE;
            SetStep(STEP_CYCLE_WAIT_PROBE_OPEN);
            return CMD_CYCLE_PROBE_OPEN;

        case STEP_CYCLE_WAIT_PROBE_OPEN:
            if(!data.trayIn || !data.probeOpen) return CMD_NONE;
            SetStep(STEP_WAIT_TRAY_OUT);
            return CMD_CYCLE_TRAY_OUT;

        case STEP_READ_TRAY_ID:
            // 2. 일반 PLC 블록에서 유효한 ID가 준비되어야 화면/트레이에 적용한다.
            if(!data.trayIdReady) return CMD_NONE;
            SetStep(STEP_READ_CELL_DATA);
            return CMD_READ_TRAY_ID;

        case STEP_READ_CELL_DATA:
            // 3. 셀 유무 읽기를 명령하고, 다음 유효 주기에 셀 개수와 시작 지연을 판단한다.
            SetStep(STEP_WAIT_START_DELAY);
            return CMD_READ_CELL_DATA;

        case STEP_WAIT_START_DELAY:
            // 4. 실제 셀이 있어야 한다. 지연이 끝난 뒤 시리얼 모드를 분기한다.
            if(waitCount < UINT_MAX) ++waitCount;
            if(data.cellCount <= 0) return CMD_NONE;
            if(waitCount <= sequenceSetting.startDelayCount) return CMD_NONE;
            // 상시 읽기는 투입 시 시리얼을 기다리거나 비교하지 않는다.
            // 테스트모드도 실제 셀 유무를 확인한 뒤 정상 측정 경로로 진행한다.
            if(data.skipCellSerial || data.cellSerialContinuousRead)
            {
                SetStep(STEP_WAIT_PROBE_CLOSE);
                return CMD_PROBE_CLOSE;
            }
            SetStep(STEP_WAIT_CELL_SERIAL);
            return CMD_PROBE_CLOSE_AND_READ_CELL_SERIAL;

        case STEP_WAIT_CELL_SERIAL:
            // 5. 전체 시리얼 완료본만 셀 개수와 비교한다. 시간 경계에서는 완료를 먼저 확인한다.
            //    불일치/시간 초과는 오류 대기로 진입하며 작업자 SAVE/CANCEL 전까지 진행하지 않는다.
            if(data.serialComplete)
            {
                if(data.serialCount == data.cellCount)
                {
                    SetStep(STEP_WAIT_PROBE_CLOSE);
                    return CMD_SAVE_CELL_SERIAL;
                }
                SetStep(STEP_WAIT_CELL_SERIAL_ERROR);
                return CMD_CELL_SERIAL_COUNT_ERROR;
            }
            if(waitCount < UINT_MAX) ++waitCount;
            if(waitCount <= sequenceSetting.cellSerialTimeoutCount) return CMD_NONE;
            SetStep(STEP_WAIT_CELL_SERIAL_ERROR);
            return CMD_CELL_SERIAL_TIMEOUT;

        case STEP_WAIT_PROBE_CLOSE:
        case STEP_WAIT_REMEASURE_PROBE_CLOSE:
            // 6. 트레이가 유지되고 프로브가 닫혀야 시작한다. 자동 재개폐 횟수는 실제 시작 때만 증가한다.
            if(!data.probeClosed || !data.trayIn) return CMD_NONE;
            {
                const bool remeasure = currentStep == STEP_WAIT_REMEASURE_PROBE_CLOSE;
                if(remeasure && automaticProbeRemeasure) ++probeRemeasureDoneCount;
                automaticProbeRemeasure = false;
                SetStep(STEP_WAIT_MEASURE_COMPLETE); // 명령 실행보다 먼저 대기로 전환하여 중복 시작 방지.
                return remeasure ? CMD_REMEASURE_START : CMD_MEASURE_START;
            }

        case STEP_WAIT_PROBE_OPEN:
            // 7. 결과 저장/PLC 송신 완료 이후 진입한다. Auto + 열림 확인 후 재측정 또는 배출을 판단한다.
            if(!data.autoMode || !data.probeOpen) return CMD_NONE;
            return AutomaticTrayOut(data.ngCount, data.cellCount, data.ngLimit);

        case STEP_WAIT_TRAY_OUT:
            // 8. TRAY IN 해제를 확인해야 배출 출력을 정리하고 다음 트레이를 받을 수 있다.
            if(data.trayIn) return CMD_NONE;
            SetStep(STEP_WAIT_TRAY_IN);
            return CMD_TRAY_OUT_COMPLETE;

        // 아래 단계는 타이머만으로 해제되지 않는다. 작업자 선택/결과 마감 완료가 다음 단계를 통지한다.
        case STEP_WAIT_CELL_SERIAL_ERROR:
        case STEP_WAIT_MEASURE_COMPLETE:
        case STEP_WAIT_NG_ERROR:
        case STEP_ERROR_STOP:
            return CMD_NONE;
    }
    StopWithError();
    return CMD_NONE;
}

// 사용자 SAVE 승인에 따라 프로브 닫힘 대기로 진행한다. 실제 시리얼 저장은 폼에서 처리한다.
bool TAutoInspectionSequence::SaveCellSerialAfterError()
{
    if(currentStep != STEP_WAIT_CELL_SERIAL_ERROR) return false;
    SetStep(STEP_WAIT_PROBE_CLOSE);
    return true;
}

// 시리얼 오류 상태에서 수신 대기로 되돌아간다. 실제 수신 요청은 폼에서 실행한다.
bool TAutoInspectionSequence::RetryCellSerialRead()
{
    if(currentStep != STEP_WAIT_CELL_SERIAL_ERROR) return false;
    SetStep(STEP_WAIT_CELL_SERIAL);
    return true;
}

// 재측정 가능한 단계에서 프로브 닫힘 대기로 변경한다. 진행 중 중복 요청은 거절한다.
bool TAutoInspectionSequence::StartRemeasure()
{
    // 대기·수동 화면에서도 기존 재측정 버튼을 사용할 수 있다.
    if(currentStep != STEP_WAIT_TRAY_IN && currentStep != STEP_WAIT_NG_ERROR && currentStep != STEP_WAIT_PROBE_OPEN)
        return false;
    automaticProbeRemeasure = false; // 작업자가 직접 누른 재측정은 자동 횟수와 구분.
    SetStep(STEP_WAIT_REMEASURE_PROBE_CLOSE);
    return true;
}

// 측정 결과 처리 완료를 받아 프로브 열림 대기로 변경한다. 중복/다른 단계의 완료는 무시한다.
bool TAutoInspectionSequence::SetMeasureComplete()
{
    if(currentStep != STEP_WAIT_MEASURE_COMPLETE) return false;
    SetStep(STEP_WAIT_PROBE_OPEN);
    return true;
}

// 적재된 셀의 NG 수를 알람 설정값과 비교한다.
bool TAutoInspectionSequence::IsNgCountError(int ngCount, int cellCount, int ngLimit)
{
    // NgCount는 실제 셀의 IR/OCV 불량 수이며 PLC의 ngCount와 다르다.
    //* 2026-12-02 전량 NG 알람. 현장에서 주석해제
    // return (cellCount > 0 && ngCount == cellCount) || ngCount > ngLimit;
    return ngCount > ngLimit;
}

// 정상 자동 배출 판단: NG 오류 대기 또는 트레이 배출 명령을 반환한다.
TAutoInspectionCommand TAutoInspectionSequence::AutomaticTrayOut(int ngCount, int cellCount, int ngLimit)
{
    if(currentStep != STEP_WAIT_PROBE_OPEN) return CMD_NONE;
    // 2번 재측정은 NG 알람 기준과 별개: 불량이 남고 설정 횟수가 남으면 먼저 재개폐.
    if(ngCount > 0 && probeRemeasureDoneCount < sequenceSetting.probeRemeasureCount)
    {
        automaticProbeRemeasure = true;
        SetStep(STEP_WAIT_REMEASURE_PROBE_CLOSE);
        return CMD_REQUEST_PROBE_REMEASURE;
    }
    if(IsNgCountError(ngCount, cellCount, ngLimit))
    {
        SetStep(STEP_WAIT_NG_ERROR);
        return CMD_NG_ERROR;
    }
    SetStep(STEP_WAIT_TRAY_OUT);
    return CMD_TRAY_OUT;
}

// 운영자가 요청한 강제 배출 단계로 변경한다. NG 판정은 생략하고 중복 배출 요청은 무시한다.
TAutoInspectionCommand TAutoInspectionSequence::ForceTrayOut()
{
    if(currentStep == STEP_WAIT_TRAY_OUT) return CMD_NONE;
    automaticProbeRemeasure = false;
    SetStep(STEP_WAIT_TRAY_OUT);
    return CMD_TRAY_OUT;
}

// 자동 단계 진행을 오류 정지로 고정한다. PLC 비상정지나 이동 명령을 출력하지 않는다.
void TAutoInspectionSequence::StopWithError() { SetStep(STEP_ERROR_STOP); }

// 현재 단계가 측정 준비/측정 완료/프로브 대기 구간인지 반환한다.
bool TAutoInspectionSequence::IsMeasureStep() const
{
    return currentStep == STEP_WAIT_PROBE_CLOSE || currentStep == STEP_WAIT_REMEASURE_PROBE_CLOSE ||
           currentStep == STEP_WAIT_MEASURE_COMPLETE || currentStep == STEP_WAIT_PROBE_OPEN;
}

// 단계 이름을 로그용 문자열로 반환한다.
const char *TAutoInspectionSequence::GetStepName(TAutoInspectionStep step)
{
    switch(step)
    {
        case STEP_WAIT_TRAY_IN: return "STEP_WAIT_TRAY_IN";
        case STEP_READ_TRAY_ID: return "STEP_READ_TRAY_ID";
        case STEP_READ_CELL_DATA: return "STEP_READ_CELL_DATA";
        case STEP_WAIT_START_DELAY: return "STEP_WAIT_START_DELAY";
        case STEP_WAIT_CELL_SERIAL: return "STEP_WAIT_CELL_SERIAL";
        case STEP_WAIT_CELL_SERIAL_ERROR: return "STEP_WAIT_CELL_SERIAL_ERROR";
        case STEP_WAIT_PROBE_CLOSE: return "STEP_WAIT_PROBE_CLOSE";
        case STEP_WAIT_REMEASURE_PROBE_CLOSE: return "STEP_WAIT_REMEASURE_PROBE_CLOSE";
        case STEP_WAIT_MEASURE_COMPLETE: return "STEP_WAIT_MEASURE_COMPLETE";
        case STEP_WAIT_PROBE_OPEN: return "STEP_WAIT_PROBE_OPEN";
        case STEP_WAIT_NG_ERROR: return "STEP_WAIT_NG_ERROR";
        case STEP_WAIT_TRAY_OUT: return "STEP_WAIT_TRAY_OUT";
        // 공운전모드
        case STEP_CYCLE_WAIT_PROBE_CLOSE: return "CYCLE_WAIT_PROBE_CLOSE";
        case STEP_CYCLE_WAIT_PROBE_OPEN: return "CYCLE_WAIT_PROBE_OPEN";
        case STEP_ERROR_STOP: return "STEP_ERROR_STOP";
    }
    return "InvalidState";
}
