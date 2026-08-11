# UniteFx IPC protocol (from Ghidra Lib.dll 1.8.0)

## Per-instance audio map

| | |
|---|---|
| Name | `Global\UniteFxMappingObject1.8.0` + decimal(id) |
| Size | **0x40034** (52 + 256 KiB) |

```
+0x00  BYTE  identity[0x28]   // device blob
+0x28  DWORD field28          // cleared when APO consumes
+0x2C  DWORD ready            // 1 = host wrote samples
+0x30  DWORD byteCount        // payload bytes, max 0x40000
+0x34  float samples[]        // IEEE float PCM interleaved
```

### Host → APO
1. Lock `Global\UniteFxTransferMutex1.8.0` + id  
2. Write samples at `+0x34`, set `byteCount`, set `ready = 1`  
3. Unlock mutex  
4. (APO will `SetEvent` on Callback when it needs more)

### APO → Host ack
- `Global\UniteFxControlCallback1.8.0` + id — signaled after receive  
- `Global\UniteFxCallback1.8.0` + id — APO requests next chunk  

## Register table

| | |
|---|---|
| Name | `Global\UniteFxRegisterMappingObject1.8.0` |
| Mutex | `Global\UniteFxRegisterMappingMutex1.8.0` |
| Size | **0x14B4** |
| Slots | **20** |

```
+0x00  byte  inUse[20]
+0x14  DWORD field1[20]
+0x64  DWORD field2[20]   // written as 8
+0xB4  wchar deviceId[20][0x80]
```

## APOProcess (RT_CODE)

1. Call original APO if present  
2. Accept buffer flags 1 (VALID) or 2 (SILENT)  
3. SILENT → zero buffer  
4. Pull inject scratch (`channels * frames * 8` floats)  
5. If `FilterBlockVoice` → **replace** mic with inject  
6. Else → `mic * gain + inject`  
7. Copy to output, propagate flags  

## Test without Soundpad

```powershell
# After APO is locked/registered (or create map manually):
.\build\bin\Release\InjectTest.exe 0 sine 48000
```
