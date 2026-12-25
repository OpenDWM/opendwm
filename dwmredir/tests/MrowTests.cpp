// The MROW rows on their own.

#include <windows.h>
#include <process.h>

#include "CMilWindowManager.h"
#include "CMrowReader.h"
#include "Test.h"

namespace
{
    typedef CLocalMrowWriter<SharedBufferDataDwm> Writer;
    typedef CMrowReader<SharedBufferDataDwm> Reader;
}

TEST(Mrow_RowsStartZeroedAndTheReaderSeesTheNewestRow)
{
    Writer *pWriter = nullptr;
    CHECK_EQ(Writer::Create(nullptr, &pWriter), S_OK);
    Reader *pReader = nullptr;
    CHECK_EQ(pWriter->GetReader(&pReader), S_OK);

    const SharedBufferDataDwm *pRow = nullptr;
    CHECK_EQ(pReader->GetReadPointer(0, &pRow), S_OK);
    CHECK_EQ(pRow->token, 0);
    CHECK_EQ(pReader->ReleaseReadPointer(pRow), S_OK);

    for (UINT64 i = 1; i < 10; ++i)
    {
        SharedBufferDataDwm row = {i, (UINT)i, (UINT)i, i};
        CHECK_EQ(pWriter->UpdateData(&row), S_OK);
        CHECK_EQ(pReader->GetReadPointer(0, &pRow), S_OK);
        CHECK_EQ(pRow->token, i);
        CHECK_EQ(pReader->ReleaseReadPointer(pRow), S_OK);
    }

    // A second reader keeps its row until it lets go, while the writer moves on.
    Reader *pSecond = nullptr;
    CHECK_EQ(pWriter->GetReader(&pSecond), S_OK);
    const SharedBufferDataDwm *pHeld = nullptr;
    CHECK_EQ(pSecond->GetReadPointer(0, &pHeld), S_OK);
    SharedBufferDataDwm row = {100, 100, 100, 100};
    CHECK_EQ(pWriter->UpdateData(&row), S_OK);
    row.token = 101;
    CHECK_EQ(pWriter->UpdateData(&row), S_OK);
    CHECK_EQ(pReader->GetReadPointer(0, &pRow), S_OK);
    CHECK_EQ(pRow->token, 9);
    CHECK_EQ(pReader->ReleaseReadPointer(pRow), S_OK);
    CHECK_EQ(pHeld->token, 9);
    CHECK_EQ(pSecond->ReleaseReadPointer(pHeld), S_OK);
    CHECK_EQ(pReader->GetReadPointer(0, &pRow), S_OK);
    CHECK_EQ(pRow->token, 101);
    CHECK_EQ(pReader->ReleaseReadPointer(pRow), S_OK);

    delete pReader;
    delete pSecond;
    delete pWriter;
}

namespace
{
    const int c_cMrowUpdates = 200000;

    struct MrowThreadData
    {
        Writer *pWriter;
        Reader *pReader;
        volatile LONG fDone;
        LONG cTorn;
        LONG cBackwards;
        LONG cReads;
    };

    unsigned __stdcall MrowWriterThread(void *pv)
    {
        MrowThreadData *pData = static_cast<MrowThreadData *>(pv);
        for (UINT64 i = 1; i <= c_cMrowUpdates; ++i)
        {
            SharedBufferDataDwm row = {i, (UINT)i, (UINT)i, i};
            pData->pWriter->UpdateData(&row);
        }
        InterlockedExchange(&pData->fDone, 1);
        return 0;
    }

    unsigned __stdcall MrowReaderThread(void *pv)
    {
        MrowThreadData *pData = static_cast<MrowThreadData *>(pv);
        UINT64 uLast = 0;
        while (!pData->fDone)
        {
            const SharedBufferDataDwm *pRow = nullptr;
            if (SUCCEEDED(pData->pReader->GetReadPointer(0, &pRow)) && pRow)
            {
                SharedBufferDataDwm row = *pRow;
                pData->pReader->ReleaseReadPointer(pRow);
                if (row.token != row.iRead || row.token != row.iNextWrite || row.token != row.tokenLast)
                    InterlockedIncrement(&pData->cTorn);
                if (row.token < uLast)
                    InterlockedIncrement(&pData->cBackwards);
                uLast = row.token;
                InterlockedIncrement(&pData->cReads);
            }
        }
        return 0;
    }
}

// The promised property across threads: every field of a row carries the same number, so a row written while it was being
// read shows up, and a row never goes back.
TEST(Mrow_NoTornRows)
{
    MrowThreadData data = {};
    CHECK_EQ(Writer::Create(nullptr, &data.pWriter), S_OK);
    CHECK_EQ(data.pWriter->GetReader(&data.pReader), S_OK);

    HANDLE rghThreads[3];
    rghThreads[0] = (HANDLE)_beginthreadex(nullptr, 0, MrowWriterThread, &data, 0, nullptr);
    // Two readers on one reader object: it holds no state of its own, only the wrapper.
    rghThreads[1] = (HANDLE)_beginthreadex(nullptr, 0, MrowReaderThread, &data, 0, nullptr);
    rghThreads[2] = (HANDLE)_beginthreadex(nullptr, 0, MrowReaderThread, &data, 0, nullptr);
    WaitForMultipleObjects(ARRAYSIZE(rghThreads), rghThreads, TRUE, INFINITE);
    for (HANDLE h : rghThreads)
        CloseHandle(h);

    CHECK_EQ(data.cTorn, 0);
    CHECK_EQ(data.cBackwards, 0);
    CHECK(data.cReads > 0);

    delete data.pReader;
    delete data.pWriter;
}
