# CMutexHandle

A mutex. Base: `CSynchronizableHandle`. Size 8.

| Method | Address | Behaviour | Line |
|---|---|---|---|
| `CMutexHandle(h)` | `0x100001C28` | | |
| `Create(fOwner, name)` | `0x100004408` | `CreateMutexW`. **The original writes `CDwmAppHost::s_hMutexWait`, not `this`:** the only mutex is that one, and LTCG built the object in. Ours uses `this`, and `s_hMutexWait` is the only caller | `0xFD` |
| `Release` | `0x100001AC4` | `ReleaseMutex` | `0x10E` |

Open questions: none.
