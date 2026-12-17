
#pragma once

namespace retrace {

enum class frame_queue_policy { block, drop_oldest, drop_newest };

enum class frame_push_status { accepted, dropped, closed };

} // namespace retrace
