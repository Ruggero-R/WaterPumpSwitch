#pragma once

#include "../control/Control.h"

namespace water_pump {
namespace board {
namespace giga {

class ScheduleRequestPort {
public:
    virtual ~ScheduleRequestPort() {}
    virtual ScheduleRequestStatus submit(const ScheduleRequest& request) = 0;
};

}
}
}
