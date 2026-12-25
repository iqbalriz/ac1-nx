// banjo-nx (package 27c): QueueKickFlush. See banjo_renut_checks.h.
#include "renut_engine/gpu/banjo_renut_checks.h"

#include "renut_engine/gpu/backend/render_thread.h"
#include "renut_engine/gpu/render/draw.h"
#include "renut_engine/gpu/render/textures.h"
#include "renut_engine/gpu/backend/video.h"
#if !defined(__SWITCH__)
#include "ac1_late_writes.h"  // ac1-nx (2026-12-26): a diagnostic
#endif

namespace banjo::renut_gpu::checks {

void QueueKickFlush() {
  // sasrt-nx (2026-12-02, sasrt_renut_kick_stream_copies): the dynamic vertex streams of the draws since the last kick,
  // copied now on the game thread (before the fence lets it write the next frame's); the flush converts from them.
  auto copies = ::renut::gpu::SasrtTakeKickCopies();
  ::renut::gpu::render_thread::Queue([copies = std::move(copies)]() mutable {
    if (copies)
      ::renut::gpu::SasrtSetKickCopies(std::move(copies));
#if !defined(__SWITCH__)
    ::ac1::late_writes::KickWait();
#endif
    ::renut::gpu::FlushVertexFillsLocked();
    ::renut::gpu::SasrtSetKickCopies(nullptr);
    ::renut::gpu::FlushTextureFillsLocked();
    ::renut::gpu::Video::KickLocked();  // banjo-nx (2026-10-19): the ring cleaner and the kick submits
  });
}

}  // namespace banjo::renut_gpu::checks
