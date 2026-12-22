#pragma once

#include "../control/Control.h"

namespace water_pump {
namespace board {
namespace opta {

inline Decision decideRelayCommand(const DecisionContext& context) {
    return evaluate(context);
}

}
}
}
