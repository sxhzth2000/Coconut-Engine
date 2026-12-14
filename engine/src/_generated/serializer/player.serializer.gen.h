#pragma once
#include "runtime\core\meta\reflection_example\player.h"

namespace Coconut{
    template<>
    Json Serializer::write(const Player& instance);
    template<>
    Player& Serializer::read(const Json& json_context, Player& instance);
}//namespace Coconut

