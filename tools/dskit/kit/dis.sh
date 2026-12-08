#!/bin/bash
# Static: disassemble an RVA range of the pinned ds.exe (objdump). Usage: dis.sh START_RVA END_RVA
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
s=$(printf '0x%x' $((0x140000000+$1))); e=$(printf '0x%x' $((0x140000000+$2)))
x86_64-w64-mingw32-objdump -d -M intel --no-show-raw-insn --start-address=$s --stop-address=$e $SLOTS/s0/ds.exe | tail -n +8
