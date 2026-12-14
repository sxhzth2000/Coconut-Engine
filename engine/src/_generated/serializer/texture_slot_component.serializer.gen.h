#pragma once
#include "runtime\resource\res_type\components\texture_slot_component.h"

namespace Coconut{
    template<>
    Json Serializer::write(const TextureSlotComponent& instance);
    template<>
    TextureSlotComponent& Serializer::read(const Json& json_context, TextureSlotComponent& instance);
}//namespace Coconut

