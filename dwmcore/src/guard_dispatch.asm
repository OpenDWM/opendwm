; The control-flow-guard dispatch pointer delayimp.lib's __delayLoadHelper2 calls through. vcruntime normally
; provides it; with /NODEFAULTLIB the DLL supplies a dispatcher without checks (the target is in rax).

_TEXT SEGMENT
__guard_dispatch_icall_nop PROC
    jmp rax
__guard_dispatch_icall_nop ENDP

; Where a write past an array on the stack ends (/GS; with /GL the compiler sees more of them): vcruntime's, a fast
; fail with FAST_FAIL_RANGE_CHECK_FAILURE.
PUBLIC __report_rangecheckfailure
__report_rangecheckfailure PROC
    mov ecx, 8
    int 29h
__report_rangecheckfailure ENDP
_TEXT ENDS

CONST SEGMENT
PUBLIC __guard_dispatch_icall_fptr
__guard_dispatch_icall_fptr DQ __guard_dispatch_icall_nop

; The load configuration, which delayimp.lib reads the guard flags of (none): a link without /LTCG makes one up. All
; zeros but the size, Windows 7's; the space is a current IMAGE_LOAD_CONFIG_DIRECTORY64's.
PUBLIC _load_config_used
ALIGN 8
_load_config_used DD 70h
    DB 13Ch DUP (0)
CONST ENDS

END
