// PORT10: the applications' messages (src/platform/AppMessages.h; docs/dcomp-plan.md D3) against fakes of 10240's
// CoreMessaging (FakeCoreMessaging.h): the messaging thread's session and conversation as 10240's dwmcore makes them,
// the attaches and the messages it runs in order, and the end. Every CoreMessaging call is on that thread.

#include "Test.h"

#include <string.h>

#include "FakeCoreMessaging.h"
#include "FakeWin7Imports.h"
#include "platform/AppMessages.h"

namespace
{
typedef HRESULT(STDMETHODCALLTYPE *PFN_QueryInterface)(void *, REFIID, void **);
typedef HRESULT(STDMETHODCALLTYPE *PFN_OnItemMessage)(void *, void *, void *, UINT);
typedef HRESULT(STDMETHODCALLTYPE *PFN_OnPeerConnected)(void *, UINT, UINT, UINT, void **);

const GUID c_iidConversationCallbacks = {0x6DFAE6DA, 0x7941, 0x4C1E, {0xA5, 0x65, 0xC1, 0x81, 0x61, 0xB3, 0x00, 0x18}};
}

TEST(Platform_10240_AppMessages)
{
    using FakeCoreMessaging::WaitFor;
    bool fInstalled = FakeCoreMessaging::Install();
    CHECK(fInstalled);
    if (!fInstalled)
    {
        BindPlatformFakes();
        return;
    }
    const FakeCoreMessaging::Record &record = FakeCoreMessaging::GetRecord();
    const AppMessages::Counts before = AppMessages::GetCounts();
    const AppMessages::Counts &counts = AppMessages::GetCounts();

    // 10240's CMessageConversationHost::Initialize, on the messaging thread: a port with a descriptor, the conversation
    // on it, a sender.
    AppMessages::Start();
    CHECK(WaitFor([&] { return record.fHostArgs; }));
    CHECK(record.sessionThread != 0 && record.sessionThread != GetCurrentThreadId());
    CHECK(record.fDescriptor);
    CHECK(wcscmp(record.szConversation, L"System\\CompositionEngine") == 0);
    CHECK_EQ(record.rgMode[0], 1u);
    CHECK_EQ(record.rgMode[1], 1u);
    CHECK_EQ(record.rgMode[2], 1u);
    CHECK(record.pCallbacks != nullptr);
    if (record.pCallbacks)
    {
        // The callbacks answer their interface and take no items.
        void *const *pVtbl = *static_cast<void *const *const *>(record.pCallbacks);
        void *pv = nullptr;
        CHECK_EQ(reinterpret_cast<PFN_QueryInterface>(pVtbl[0])(record.pCallbacks, c_iidConversationCallbacks, &pv),
                 S_OK);
        CHECK(pv == record.pCallbacks);
        CHECK_EQ(reinterpret_cast<PFN_OnItemMessage>(pVtbl[3])(record.pCallbacks, nullptr, nullptr, 0),
                 static_cast<HRESULT>(0x87B2000D));
        CHECK_EQ(reinterpret_cast<PFN_OnPeerConnected>(pVtbl[4])(record.pCallbacks, 1, 2, 3, &pv), S_OK);
    }

    // CHANNEL_SETCALLBACKID's conversation: the server's answer counted.
    AppMessages::AttachClient(5, 0xD04);
    CHECK(WaitFor([&] { return counts.attached == before.attached + 1; }));
    CHECK_EQ(record.attachedConversation, 5u);
    CHECK_EQ(record.attachedProcess, 0xD04u);
    FakeCoreMessaging::SetAttachResult(S_FALSE);
    AppMessages::AttachClient(6, 0xD04);
    CHECK(WaitFor([&] { return counts.refused == before.refused + 1; }));

    // 10240's messages, in order: an animation's (1), its time event (kind 0, two UINTs) and its handoff value (kind
    // 1, a float passed as a double), to {conversation, item}.
    AppMessages::SendTimeEvent(5, 2, 0, 1);
    AppMessages::SendHandoffValue(5, 3, 30.5f);
    CHECK(WaitFor([&] { return record.cSent == 2; }));
    const FakeCoreMessaging::Sent &event = record.rgSent[0];
    CHECK_EQ(event.conversation, 5u);
    CHECK_EQ(event.item, 2u);
    CHECK_EQ(event.message, 1);
    CHECK_EQ(event.kind, 0);
    const BYTE rgbEventFormat[] = {2, 7, 7, 0};
    CHECK(memcmp(event.rgbFormat, rgbEventFormat, 4) == 0);
    CHECK_EQ(event.rgValue[0], 0u);
    CHECK_EQ(event.rgValue[1], 1u);
    const FakeCoreMessaging::Sent &handoff = record.rgSent[1];
    CHECK_EQ(handoff.item, 3u);
    CHECK_EQ(handoff.kind, 1);
    const BYTE rgbHandoffFormat[] = {1, 9, 0};
    CHECK(memcmp(handoff.rgbFormat, rgbHandoffFormat, 3) == 0);
    CHECK_NEAR(handoff.value, 30.5, 0.0);
    CHECK(WaitFor([&] { return counts.handoffValues == before.handoffValues + 1; }));
    CHECK_EQ(counts.timeEvents - before.timeEvents, 1ull);

    // D7e4: an expression's state change (0), its kind the value's type (0 a scalar .. 5 a 4x4 matrix): the event (3, an
    // int), then a scalar as a double (9), or the floats as a blob (14) of their size; a visual's property change (3),
    // kind 1 a vector2 and 2 a vector3: the property (7), then the floats. 0x87B20805 from a state change's send is
    // success; from a property change's, a failure.
    const float rgf[3] = {1.0f, 2.0f, 3.0f};
    const float scalar = 0.25f;
    AppMessages::SendStateChange(5, 8, 1, 2, rgf, 3);
    AppMessages::SendStateChange(5, 9, 16, 0, &scalar, 1);
    AppMessages::SendPropertyChange(5, 10, 24, 2, rgf, 3);
    AppMessages::SendPropertyChange(5, 11, 25, 1, rgf, 2);
    CHECK(WaitFor([&] { return record.cSent == 6; }));
    const FakeCoreMessaging::Sent &state = record.rgSent[2];
    CHECK(state.conversation == 5 && state.item == 8 && state.message == 0 && state.kind == 2);
    const BYTE rgbStateFormat[] = {2, 3, 14, 0x0C, 0, 0};
    CHECK(memcmp(state.rgbFormat, rgbStateFormat, 6) == 0);
    CHECK_EQ(state.rgValue[0], 1u);
    CHECK(state.cbBlob == 12 && memcmp(state.rgf, rgf, 12) == 0);
    const FakeCoreMessaging::Sent &noTarget = record.rgSent[3];
    CHECK(noTarget.item == 9 && noTarget.message == 0 && noTarget.kind == 0);
    const BYTE rgbScalarFormat[] = {2, 3, 9, 0};
    CHECK(memcmp(noTarget.rgbFormat, rgbScalarFormat, 4) == 0);
    CHECK_EQ(noTarget.rgValue[0], 16u);
    CHECK_NEAR(noTarget.value, 0.25, 0.0);
    const FakeCoreMessaging::Sent &offset = record.rgSent[4];
    CHECK(offset.item == 10 && offset.message == 3 && offset.kind == 2);
    const BYTE rgbOffsetFormat[] = {2, 7, 14, 0x0C, 0, 0};
    CHECK(memcmp(offset.rgbFormat, rgbOffsetFormat, 6) == 0);
    CHECK_EQ(offset.rgValue[0], 24u);
    CHECK(offset.cbBlob == 12 && memcmp(offset.rgf, rgf, 12) == 0);
    const FakeCoreMessaging::Sent &size = record.rgSent[5];
    CHECK(size.item == 11 && size.message == 3 && size.kind == 1);
    const BYTE rgbSizeFormat[] = {2, 7, 14, 0x08, 0, 0};
    CHECK(memcmp(size.rgbFormat, rgbSizeFormat, 6) == 0);
    CHECK(size.rgValue[0] == 25 && size.cbBlob == 8);
    CHECK(WaitFor([&] { return counts.propertyChanges == before.propertyChanges + 2; }));
    CHECK_EQ(counts.stateChanges - before.stateChanges, 2ull);
    const UINT64 failed = counts.failed;
    FakeCoreMessaging::SetSendResult(static_cast<HRESULT>(0x87B20805));
    AppMessages::SendStateChange(5, 8, 2, 1, rgf, 2);
    AppMessages::SendPropertyChange(5, 10, 24, 2, rgf, 3);
    CHECK(WaitFor([&] { return record.cSent == 8; }));
    CHECK(WaitFor([&] { return counts.failed == failed + 1; }));
    CHECK_EQ(counts.stateChanges - before.stateChanges, 3ull);
    CHECK_EQ(counts.propertyChanges - before.propertyChanges, 2ull);
    FakeCoreMessaging::SetSendResult(S_OK);

    // The end: the queue run, a last run that returns once the queue is empty (3; 10240's 5 waits for every tracked
    // resource, which an application can hold for ever), every object let go, all on the messaging thread; nothing is
    // sent after it.
    AppMessages::SendTimeEvent(5, 4, 2, 3);
    AppMessages::Stop();
    CHECK_EQ(record.cSent, 9u);
    CHECK(record.cRun == 1 && record.rgRun[0] == 3);
    CHECK(FakeCoreMessaging::AllReleased());
    CHECK(!record.fOtherThread);
    AppMessages::SendTimeEvent(5, 2, 0, 1);
    AppMessages::AttachClient(5, 0xD04);
    Sleep(20);
    CHECK_EQ(record.cSent, 9u);
    CHECK_EQ(counts.attached, before.attached + 1);

    BindPlatformFakes();
}
