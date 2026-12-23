#pragma once
#include <fwpmu.h>

// MinGW supplies the WFP API but omits these Windows SDK GUID constants.
static const GUID aleLayers[] = {
    {0xc38d57d1,0x05a7,0x4c33,{0x90,0x4f,0x7f,0xbc,0xee,0xe6,0x0e,0x82}},
    {0x4a72393b,0x319f,0x44bc,{0x84,0xc3,0xba,0x54,0xdc,0xb3,0xb6,0xb4}},
    {0xe1cd9fe7,0xf4b5,0x4273,{0x96,0xc0,0x59,0x2e,0x48,0x7b,0x86,0x50}},
    {0xa3b42c97,0x9f04,0x4672,{0xb8,0x7e,0xce,0xe9,0xc4,0x83,0x25,0x7f}}
};
static const GUID aleApp={0xd78e1e87,0x8644,0x4ea5,{0x94,0x37,0xd8,0x09,0xec,0xef,0xc9,0x71}};
static const GUID universal={0xeebecc03,0xced4,0x4380,{0x81,0x9a,0x27,0x34,0x39,0x7b,0x2b,0x74}};

static DWORD setBlocks(const AppPolicy& policy) {
    static HANDLE session=nullptr;
    HANDLE next=nullptr;
    DWORD failure=0;
    for(int i=0;policy.enabled && i<policy.count;i++) {
        DWORD err=0;
        const auto& rule=policy.rules[i];
        if(!rule.block) continue;
        if(!next) {
            FWPM_SESSION0 options{};
            options.flags=1; // FWPM_SESSION_FLAG_DYNAMIC
            err=FwpmEngineOpen0(nullptr,RPC_C_AUTHN_WINNT,nullptr,&options,&next);
            if(err) {failure=err;break;}
        }
        FWP_BYTE_BLOB *id=nullptr;
        err=FwpmGetAppIdFromFileName0(rule.path,&id);
        // A removed executable must not disable filters for unrelated programs.
        if(err) {failure=err;continue;}
        FWPM_FILTER_CONDITION0 condition{};
        condition.fieldKey=aleApp;
        condition.matchType=FWP_MATCH_EQUAL;
        condition.conditionValue.type=FWP_BYTE_BLOB_TYPE;
        condition.conditionValue.byteBlob=id;
        for(const GUID& layer:aleLayers) {
            FWPM_FILTER0 f{};
            f.displayData.name=const_cast<wchar_t*>(L"kitewifi application block");
            f.layerKey=layer;
            f.subLayerKey=universal;
            f.action.type=FWP_ACTION_BLOCK;
            f.numFilterConditions=1;
            f.filterCondition=&condition;
            err=FwpmFilterAdd0(next,&f,nullptr,nullptr);
            if(err) failure=err;
        }
        FwpmFreeMemory0((void**)&id);
    }
    // Closing the previous session also releases removed rules on a partial failure.
    if(session) FwpmEngineClose0(session);
    session=next;
    return failure;
}
