#pragma once
#include "runtime\resource\res_type\components\rigid_body_component.h"

namespace Coconut{
    template<>
    Json Serializer::write(const RigidBodyComponent& instance);
    template<>
    RigidBodyComponent& Serializer::read(const Json& json_context, RigidBodyComponent& instance);
}//namespace Coconut

