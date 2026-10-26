# Switch regression tests

Candidate 2 adds `bash tools/test-startup-settings.sh`. This links the production memory settings container and exercises the fresh-container binding copy that crashed Candidate 1 before the first frame. It covers absent and empty sections, duplicate bindings, explicit unbound controls, section replacement, eight players and repeated starts without mutating the input settings. The original Candidate 1 implementation segfaults under this test; Candidate 2 passes 1,088 checks. These host tests do not initialize the Switch runtime.

For the actual Switch runtime frontend test, create an empty `frontend-test.flag` beside the NRO, or launch with `--frontend-test`. This initializes the normal runtime, settings, native input and graphics/UI, while suppressing automatic game boot and library scanning. Remove the flag and restart for normal use. It requires full application mode. Native execution is pending hardware validation; successful compilation is not evidence of a visible UI.

From the complete distribution root, run `bash tools/test-switch-policy.sh`.

This compiles a host executable against production `switch_input_policy.h`, `switch_shortcuts.h`, the HOME loader's `launch_config.h`, and DuckStation's SimpleINI header. It checks sideways physical orientation, all simultaneous combinations of ten available single-Joy-Con controls, cardinal/diagonal stick rotation, menu timing, release barriers, native/logical player IDs, PS1 multitap order/caps, regional preset selection, mapping precedence, restart serialization, explicit unbound preferences, Unicode/playlist paths and malformed/truncated HOME launch records.

These are logic/serialization tests. They do not emulate libnx services, the PS1, HOME title installation, controller hardware or a display. The separate `tools/verify-candidate.py` validates generated binary formats and embedded resources. See `docs/HARDWARE-TEST.md` in the complete distribution for the remaining acceptance round.
