# CMrowWriter

**Template family:** `CMrowWriter<T>`. **Base:** `CMrowReader<T>`. **Derived:** `CLocalMrowWriter<T>`. **Size:** `0x10`, no fields of its own. `src/CMrowReader.h`.

The writer side of the two-row buffer in `CMrowReader.md`: one non-virtual method. There is one writer per buffer, `CDxSharedHandleManager`, on the port thread.

**`0x7FF71989F30` `UpdateData(p)`:** no wrapper `0x88982F0C` (426, `0x1AA`).

1. With a Pending row, CAS `{read, pending}` to `{read, NoData}`, to withdraw it. If the CAS fails, a reader promoted it in the meantime, so Read must be the old Pending. Asserts (`mrow.h` lines `0x1C0`, `0x1C5`) check both cases, and `0x1C9` that Pending is now `NoData`.
2. The target is the row that is not Read: `read == 0 ? 1 : 0`. The 24 bytes are copied in.
3. CAS `{read, NoData}` to `{read, target}`: published. Its result is not checked.

The target is never the Read row, and Read only moves under the write lock with no other reader, so a reader's row is never written while it holds it. There is no line 468 here: dwmcore's flip chain instance has a copy that can fail, and a plain copy cannot.

**Used by:** `CDxSharedHandleManager::SendUpdatedDwmData` `0x7FF71989F0C`, which checks the result at line `0x23E`.

**Tests:** `CMrowReader.md`. The assert strings name `CMrowWriter<struct SharedBufferDataDwm>::UpdateData`.
