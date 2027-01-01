// The part of libounce that the plugin needs
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

typedef std::uint8_t u8;
typedef std::uint16_t u16;
typedef std::uint32_t u32;
typedef std::uint64_t u64;
typedef std::int32_t s32;
typedef std::int64_t s64;
typedef u32 Result;
typedef u32 Handle;

#define BIT(n) (1U << (n))
#define INVALID_HANDLE ((Handle)0)
#define CUR_THREAD_HANDLE ((Handle)0xFFFF8000)
#define CUR_PROCESS_HANDLE ((Handle)0xFFFF8001)
#define R_SUCCEEDED(res) ((res) == 0)
#define R_FAILED(res) ((res) != 0)
#define R_MODULE(res) ((res) & 0x1FF)
#define R_DESCRIPTION(res) (((res) >> 9) & 0x1FFF)
#define MAKERESULT(module, description) ((((module) & 0x1FF)) | ((description) & 0x1FFF) << 9)
#define KERNELRESULT(description) MAKERESULT(1, KernelError_##description)
#define MAKEHOSVERSION(major, minor, micro) (((u32)(major) << 16) | ((u32)(minor) << 8) | (u32)(micro))

enum { KernelError_TimedOut = 117 };
enum { Module_Libnx = 345 };
enum { LibnxError_BadInput = 11, LibnxError_NotFound = 4, LibnxError_NotInitialized = 2 };
enum { InfoType_IdleTickCount = 10, InfoType_ProgramId = 18 };
enum AppletType { AppletType_None = -2 };

u64 armGetSystemTick();
u64 armTicksToNs(u64 ticks);
void svcSleepThread(s64 ns);

struct Mutex { bool isLocked; };
void mutexInit(Mutex* mutex);
void mutexLock(Mutex* mutex);
void mutexUnlock(Mutex* mutex);

struct Event { Handle revent; Handle wevent; bool autoclear; };
Result eventCreate(Event* event, bool autoclear);
void eventClose(Event* event);
Result eventFire(Event* event);
Result eventClear(Event* event);
Result eventWait(Event* event, u64 timeoutNs);
Result svcSignalEvent(Handle handle);
Result svcWaitSynchronization(s32* index, const Handle* handles, s32 count, u64 timeoutNs);

typedef void (*ThreadFunc)(void*);
struct Thread { void* thread; };
Result threadCreate(Thread* thread, ThreadFunc func, void* arg, void* stack, std::size_t stackSize, int priority, int core);
Result threadStart(Thread* thread);
Result threadWaitForExit(Thread* thread);
Result threadClose(Thread* thread);
Result svcSetThreadCoreMask(Handle thread, s32 core, u32 mask);
Result svcGetInfo(u64* out, u32 type, Handle handle, u64 subType);
Result svcQueryMemoryMapping(u64* address, u64* outSize, u64 physicalAddress, u64 size);

struct Service { u32 session; };
Result smGetService(Service* out, const char* name);
void serviceClose(Service* service);

enum PcvModuleId { PcvModuleId_CpuBus = 0x40000001, PcvModuleId_GPU = 0x40000002, PcvModuleId_EMC = 0x40000003 };
enum PcvClockRatesListType { PcvClockRatesListType_Invalid, PcvClockRatesListType_Discrete, PcvClockRatesListType_Range };
struct ClkrstSession { PcvModuleId id; };
Result clkrstOpenSession(ClkrstSession* session, PcvModuleId id, u32 unknown);
void clkrstCloseSession(ClkrstSession* session);
Result clkrstGetClockRate(ClkrstSession* session, u32* outHz);
Result clkrstSetClockRate(ClkrstSession* session, u32 hz);
Result clkrstGetPossibleClockRates(ClkrstSession* session, u32* rates, s32 maxCount, PcvClockRatesListType* type, s32* outCount);

enum PscPmState { PscPmState_Awake, PscPmState_ReadyAwaken, PscPmState_ReadySleep, PscPmState_ReadySleepCritical, PscPmState_ReadyAwakenCritical, PscPmState_ReadyShutdown };
enum PscPmModuleId : u32 { PscPmModuleId_Tc = 17, PscPmModuleId_Fan = 33 };
struct PscPmModule { Event event; Service srv; PscPmModuleId module_id; };
Result pscmInitialize();
void pscmExit();
Result pscmGetPmModule(PscPmModule* out, PscPmModuleId id, const u32* dependencies, std::size_t dependencyCount, bool autoclear);
Result pscPmModuleGetRequest(PscPmModule* module, PscPmState* outState, u32* outFlags);
Result pscPmModuleAcknowledge(PscPmModule* module, PscPmState state);
Result pscPmModuleFinalize(PscPmModule* module);
void pscPmModuleClose(PscPmModule* module);

struct SetSysFirmwareVersion { u8 major; u8 minor; u8 micro; };
Result setsysInitialize();
void setsysExit();
Result setsysGetFirmwareVersion(SetSysFirmwareVersion* out);
void hosversionSet(u32 version);
u32 hosversionGet();
