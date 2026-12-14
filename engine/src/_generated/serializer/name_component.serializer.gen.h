#pragma once
#include "runtime\resource\res_type\components\name_component.h"

namespace Coconut{
    template<>
    Json Serializer::write(const NameComponent& instance);
    template<>
    NameComponent& Serializer::read(const Json& json_context, NameComponent& instance);
}//namespace Coconut

