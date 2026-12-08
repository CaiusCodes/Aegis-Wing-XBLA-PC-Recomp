#pragma once

struct PPCContext;

namespace aegis_wing {

// Installs a last-chance handler that writes crash_backtrace.txt beside the
// executable: an unhandled-exception filter on Windows, fault signal handlers
// on Linux (installed before main there, ahead of the SDK's own; calling this
// again changes nothing).
void InstallCrashReporter();

// Associates the current host thread with its live guest register context so
// fatal reports can include PPC state alongside the native stack.
void TrackGuestContext(PPCContext* context, const char* checkpoint);

}  // namespace aegis_wing
