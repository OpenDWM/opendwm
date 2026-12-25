// The array that holds the ghost windows' references.

#include <windows.h>

#include "CCountedObject.h"
#include "CDynamicCountedObjectArray.h"
#include "Test.h"

namespace
{
    int s_cDestroyed;

    class CTestObject : public CCountedObject
    {
    public:
        ~CTestObject() override { ++s_cDestroyed; }
    };
}

TEST(CountedArray_HoldsReferences)
{
    s_cDestroyed = 0;
    CTestObject *pFirst = HeapNew<CTestObject>();
    CTestObject *pSecond = HeapNew<CTestObject>();
    {
        CDynamicCountedObjectArray array;
        CHECK(array.Add(pFirst));
        CHECK(array.Add(pSecond));
        CHECK_EQ(pFirst->GetCount(), 2);
        CHECK(array.Get(1) == pSecond);
        CHECK(array.Get(2) == nullptr);
        CHECK_EQ(pSecond->GetCount(), 2);

        CHECK(array.Remove((ULONG)0));
        CHECK_EQ(pFirst->GetCount(), 1);
        CHECK(array.Get(0) == pSecond);
        CHECK(!array.Remove((ULONG)1));
    }
    // BUG FIX (dwm.md 10.2): the destructor releases what is left.
    CHECK_EQ(pSecond->GetCount(), 1);
    pFirst->Release();
    pSecond->Release();
    CHECK_EQ(s_cDestroyed, 2);
}
