# CMilNotifier

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7e4). A member, not a resource: of
`CMilBaseExpressionDuce` and of `CMilVisual`.

## Purpose
10240's `CNotificationResource`: the callback id an application gave a resource
(`NOTIFICATIONRESOURCE_SETCALLBACKID`), and the channel it came on, to which the resource's notifications go.

## Fields
- `m_pChannel`: a reference, or nullptr.
- `m_callbackId`: 0, none.

## Methods
| Method | 10240 | Behaviour |
|---|---|---|
| `SetCallbackId(pChannel, id)` | `CNotificationResource::ProcessSetCallbackId` 0x180111AA8 | the id and the channel, which it references |
| `ShouldNotify` | `CNotificationResource::ShouldNotify` 0x180083A50 | a channel and a callback id (a visual also checks its mask: `CPropertyChangeResource::ShouldNotify` 0x1800839B8) |
| `Post(pMessage)` | | when it should notify: the callback id in the message's first field (`data` +0), then `PostMessageToChannel` |
| `Reset`, destructor | | the channel released |

10240 copies the conversation the channel has when the id comes. Ours posts to the channel, which sends to the
conversation it has when the message comes, as `CMilAnimationDuce`'s notifications do.
