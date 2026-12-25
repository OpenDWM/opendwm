#pragma once

// docs/CResourceFactory.md: creates the server-side resource of a type (the class table of CResourceFactory.md).


#include "milcore.h"

class CComposition;
class CMilSlaveHandleTable;
class CMilSlaveResource;

class CResourceFactory
{
public:
    static HRESULT Create(CComposition *pComposition, CMilSlaveHandleTable *pTable, MIL_RESOURCE_TYPE type,
                          CMilSlaveResource **ppResource);
};
