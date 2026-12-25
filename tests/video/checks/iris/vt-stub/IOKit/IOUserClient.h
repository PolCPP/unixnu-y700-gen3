/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VT_STUB_IOUSERCLIENT_H
#define VT_STUB_IOUSERCLIENT_H
#include <IOKit/IOService.h>

enum { kIOExternalMethodArgumentsCurrentVersion = 2 };
typedef uint64_t OSAsyncReference64[8];
typedef uint64_t io_user_reference_t;
enum { kIOUserNotifyOptionCanDrop = 1 };
struct IOExternalMethodArguments {
    uint32_t version;
    uint32_t selector;
    const uint64_t *scalarInput;
    uint32_t scalarInputCount;
    uint64_t *scalarOutput;
    uint32_t scalarOutputCount;
    void *structureOutput;
    uint32_t structureOutputSize;
    const void *structureInput;
    uint32_t structureInputSize;
    uint64_t *asyncReference;
    uint32_t asyncReferenceCount;
    mach_port_name_t asyncWakePort;
    class IOMemoryDescriptor *structureInputDescriptor, *structureOutputDescriptor;
};
struct IOExternalMethodArgumentsOpaque;

class IOUserClient : public IOService {
public:
    static void setAsyncReference64(OSAsyncReference64 ref, mach_port_name_t, uint64_t fn, uint64_t context) { ref[1] = fn; ref[2] = context; }
    static void releaseAsyncReference64(OSAsyncReference64) {}
    static IOReturn sendAsyncResult64WithOptions(OSAsyncReference64, IOReturn, io_user_reference_t *, uint32_t, IOOptionBits) { return kIOReturnSuccess; }
    virtual IOReturn clientClose() { return kIOReturnSuccess; }
    virtual IOReturn callExternalMethod(uint32_t, IOExternalMethodArguments *) { return kIOReturnBadArgument; }
};

class IOUserClient2022 : public IOUserClient {
public:
    virtual IOReturn externalMethod(uint32_t, IOExternalMethodArgumentsOpaque *) { return kIOReturnBadArgument; }
};
#endif
