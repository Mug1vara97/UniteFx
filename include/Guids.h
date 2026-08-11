#pragma once
#include <guiddef.h>

// CLSIDs recovered from Lib.dll (UniteFx.dll 1.8.0)
// Middle words 0AC1 / 0AC2 / 0AC3 distinguish the registered APO classes.

// UniteFx (primary wrap APO)
// {27384E53-9860-0AC1-9519-C60EBCAA2C71}
static const CLSID CLSID_UniteFx =
{ 0x27384E53, 0x9860, 0x0AC1, { 0x95, 0x19, 0xC6, 0x0E, 0xBC, 0xAA, 0x2C, 0x71 } };

// UniteFxAggregate
// {27384E53-9860-0AC2-9519-C60EBCAA2C71}
static const CLSID CLSID_UniteFxAggregate =
{ 0x27384E53, 0x9860, 0x0AC2, { 0x95, 0x19, 0xC6, 0x0E, 0xBC, 0xAA, 0x2C, 0x71 } };

// Third registered APO CLSID (likely alternate / endpoint mode)
// {27384E53-9860-0AC3-9519-C60EBCAA2C71}
static const CLSID CLSID_UniteFxAlt =
{ 0x27384E53, 0x9860, 0x0AC3, { 0x95, 0x19, 0xC6, 0x0E, 0xBC, 0xAA, 0x2C, 0x71 } };

#define UNITEFX_VERSION_MAJOR 1
#define UNITEFX_VERSION_MINOR 8
#define UNITEFX_VERSION_PATCH 0
#define UNITEFX_VERSION_STR   L"1.8.0"

#define UNITEFX_REG_ROOT            L"SOFTWARE\\Leppsoft\\UniteFx"
#define UNITEFX_REG_ORIGINAL_APO    L"Original-Apo"
#define UNITEFX_REG_FILTER_BLOCK    L"FilterBlockVoice"
#define UNITEFX_REG_LOG_LEVEL       L"LogLevel"
#define UNITEFX_REG_MIC_AMP         L"MicAmpInDb"

// Named objects (versioned like original 1.8.0)
#define UNITEFX_CB_NAME             L"Global\\UniteFxCallback1.8.0"
#define UNITEFX_CTRL_CB_NAME        L"Global\\UniteFxControlCallback1.8.0"
#define UNITEFX_STOP_CB_NAME        L"Global\\UniteFxStopCallback1.8.0"
#define UNITEFX_TRANSFER_MUTEX      L"Global\\UniteFxTransferMutex1.8.0"
#define UNITEFX_REG_MAP_MUTEX       L"Global\\UniteFxRegisterMappingMutex1.8.0"
#define UNITEFX_REG_MAP_OBJECT      L"Global\\UniteFxRegisterMappingObject1.8.0"
#define UNITEFX_MAP_OBJECT          L"Global\\UniteFxMappingObject1.8.0"
#define UNITEFX_LOGGER_MUTEX        L"Global\\UniteFxLoggerMutex"
#define UNITEFX_CONFIG_CHANGE_EVT   L"Local\\ConfigChangeNotification"
#define UNITEFX_LOG_FILE            L"UniteFx.log"

#define UNITEFX_MAX_APO_INSTANCES   20  // from Ghidra: MemMappingRegister loop < 0x14
