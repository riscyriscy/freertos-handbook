# Runs the program under the gdb stub of QEMU up to the end of the run and lists the tasks.
# QEMU is started first, with -S -gdb tcp::1234. Run this file from the repository root:
#   gdb-multiarch -q -batch -x examples/freertos/tools/rtos_tasks.gdb build/rtos-m4-g/internals
set print frame-info short-location
source examples/freertos/tools/rtos_tasks.py
target remote :1234
break rt_finish
continue
rtos-tasks
