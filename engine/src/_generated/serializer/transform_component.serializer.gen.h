#pragma once
#include "runtime\resource\res_type\components\transform_component.h"

namespace Coconut{
    template<>
    Json Serializer::write(const TransformComponent& instance);
    template<>
    TransformComponent& Serializer::read(const Json& json_context, TransformComponent& instance);
}//namespace Coconut

