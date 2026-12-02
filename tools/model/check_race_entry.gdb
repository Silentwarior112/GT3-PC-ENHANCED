# Start a six-car Arcade race on a KMS console with this script loaded:
# gdb -nx -batch -x tools/model/check_race_entry.gdb --args \
#     build/linux-x64-game/bin/gt3pc_vk --data /path/to/install --new-game --run-for 120
# The check also catches stale table entries whose bytes encode a valid PSM.
set pagination off
set print thread-events off
set debuginfod enabled off
handle SIGUSR1 nostop noprint pass
handle SIGUSR2 nostop noprint pass
set confirm off
set $icons = 0
set $checked = 0

break CarIconMaker::drawIcon
commands
  silent
  set $icons = $icons + 1
  continue
end

tbreak envmapDrawScene
commands
  silent
  if $icons == 0
    echo No car icons were drawn before the course reflection.\n
    quit 1
  end
  if g_texselTexTable2 != 0
    printf "Course reflection inherited texture table %p after %d icons.\n", g_texselTexTable2, $icons
    quit 1
  end
  printf "Course reflection started with the secondary texture table clear after %d icons.\n", $icons
  set $checked = 1
  continue
end

run
if !$checked || $_isvoid($_exitcode)
  echo Race entry did not complete.\n
  quit 1
end
quit $_exitcode
