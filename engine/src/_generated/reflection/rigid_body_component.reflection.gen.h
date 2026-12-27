#pragma once
#include "runtime\resource\res_type\components\rigid_body_component.h"

namespace Coconut{
    class RigidBodyComponent;
namespace Reflection{
namespace TypeFieldReflectionOparator{
    class TypeRigidBodyComponentOperator{
    public:
        static const char* getClassName(){ return "RigidBodyComponent";}
        static void* constructorWithJson(const Json& json_context){
            RigidBodyComponent* ret_instance= new RigidBodyComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(RigidBodyComponent*)instance);
        }
        // base class
        static int getRigidBodyComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_motion_type(){ return "motion_type";}
        static const char* getFieldTypeName_motion_type(){ return "Coconut::RigidBodyMotionType";}
        static void set_motion_type(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->motion_type = *static_cast<Coconut::RigidBodyMotionType*>(field_value);}
        static void* get_motion_type(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->motion_type));}
        static bool isArray_motion_type(){ return false; }
        static const char* getFieldName_shape_type(){ return "shape_type";}
        static const char* getFieldTypeName_shape_type(){ return "Coconut::RigidBodyShapeType";}
        static void set_shape_type(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->shape_type = *static_cast<Coconut::RigidBodyShapeType*>(field_value);}
        static void* get_shape_type(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->shape_type));}
        static bool isArray_shape_type(){ return false; }
        static const char* getFieldName_half_extents(){ return "half_extents";}
        static const char* getFieldTypeName_half_extents(){ return "glm::vec3";}
        static void set_half_extents(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->half_extents = *static_cast<glm::vec3*>(field_value);}
        static void* get_half_extents(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->half_extents));}
        static bool isArray_half_extents(){ return false; }
        static const char* getFieldName_collider_offset(){ return "collider_offset";}
        static const char* getFieldTypeName_collider_offset(){ return "glm::vec3";}
        static void set_collider_offset(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->collider_offset = *static_cast<glm::vec3*>(field_value);}
        static void* get_collider_offset(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->collider_offset));}
        static bool isArray_collider_offset(){ return false; }
        static const char* getFieldName_radius(){ return "radius";}
        static const char* getFieldTypeName_radius(){ return "float";}
        static void set_radius(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->radius = *static_cast<float*>(field_value);}
        static void* get_radius(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->radius));}
        static bool isArray_radius(){ return false; }
        static const char* getFieldName_half_height(){ return "half_height";}
        static const char* getFieldTypeName_half_height(){ return "float";}
        static void set_half_height(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->half_height = *static_cast<float*>(field_value);}
        static void* get_half_height(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->half_height));}
        static bool isArray_half_height(){ return false; }
        static const char* getFieldName_mass(){ return "mass";}
        static const char* getFieldTypeName_mass(){ return "float";}
        static void set_mass(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->mass = *static_cast<float*>(field_value);}
        static void* get_mass(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->mass));}
        static bool isArray_mass(){ return false; }
        static const char* getFieldName_friction(){ return "friction";}
        static const char* getFieldTypeName_friction(){ return "float";}
        static void set_friction(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->friction = *static_cast<float*>(field_value);}
        static void* get_friction(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->friction));}
        static bool isArray_friction(){ return false; }
        static const char* getFieldName_restitution(){ return "restitution";}
        static const char* getFieldTypeName_restitution(){ return "float";}
        static void set_restitution(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->restitution = *static_cast<float*>(field_value);}
        static void* get_restitution(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->restitution));}
        static bool isArray_restitution(){ return false; }
        static const char* getFieldName_linear_damping(){ return "linear_damping";}
        static const char* getFieldTypeName_linear_damping(){ return "float";}
        static void set_linear_damping(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->linear_damping = *static_cast<float*>(field_value);}
        static void* get_linear_damping(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->linear_damping));}
        static bool isArray_linear_damping(){ return false; }
        static const char* getFieldName_angular_damping(){ return "angular_damping";}
        static const char* getFieldTypeName_angular_damping(){ return "float";}
        static void set_angular_damping(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->angular_damping = *static_cast<float*>(field_value);}
        static void* get_angular_damping(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->angular_damping));}
        static bool isArray_angular_damping(){ return false; }
        static const char* getFieldName_gravity_factor(){ return "gravity_factor";}
        static const char* getFieldTypeName_gravity_factor(){ return "float";}
        static void set_gravity_factor(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->gravity_factor = *static_cast<float*>(field_value);}
        static void* get_gravity_factor(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->gravity_factor));}
        static bool isArray_gravity_factor(){ return false; }
        static const char* getFieldName_linear_velocity(){ return "linear_velocity";}
        static const char* getFieldTypeName_linear_velocity(){ return "glm::vec3";}
        static void set_linear_velocity(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->linear_velocity = *static_cast<glm::vec3*>(field_value);}
        static void* get_linear_velocity(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->linear_velocity));}
        static bool isArray_linear_velocity(){ return false; }
        static const char* getFieldName_angular_velocity(){ return "angular_velocity";}
        static const char* getFieldTypeName_angular_velocity(){ return "glm::vec3";}
        static void set_angular_velocity(void* instance, void* field_value){ static_cast<RigidBodyComponent*>(instance)->angular_velocity = *static_cast<glm::vec3*>(field_value);}
        static void* get_angular_velocity(void* instance){ return static_cast<void*>(&(static_cast<RigidBodyComponent*>(instance)->angular_velocity));}
        static bool isArray_angular_velocity(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_RigidBodyComponent(){
        FieldFunctionTuple* field_function_tuple_motion_type=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_motion_type,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_motion_type,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_motion_type,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_motion_type,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_motion_type);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_motion_type);
        FieldFunctionTuple* field_function_tuple_shape_type=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_shape_type,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_shape_type,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_shape_type,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_shape_type,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_shape_type);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_shape_type);
        FieldFunctionTuple* field_function_tuple_half_extents=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_half_extents,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_half_extents,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_half_extents,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_half_extents,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_half_extents);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_half_extents);
        FieldFunctionTuple* field_function_tuple_collider_offset=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_collider_offset,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_collider_offset,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_collider_offset,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_collider_offset,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_collider_offset);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_collider_offset);
        FieldFunctionTuple* field_function_tuple_radius=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_radius,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_radius,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_radius,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_radius,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_radius);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_radius);
        FieldFunctionTuple* field_function_tuple_half_height=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_half_height,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_half_height,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_half_height,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_half_height,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_half_height);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_half_height);
        FieldFunctionTuple* field_function_tuple_mass=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_mass,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_mass,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_mass,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_mass,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_mass);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_mass);
        FieldFunctionTuple* field_function_tuple_friction=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_friction,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_friction,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_friction,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_friction,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_friction);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_friction);
        FieldFunctionTuple* field_function_tuple_restitution=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_restitution,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_restitution,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_restitution,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_restitution,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_restitution);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_restitution);
        FieldFunctionTuple* field_function_tuple_linear_damping=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_linear_damping,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_linear_damping,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_linear_damping,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_linear_damping,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_linear_damping);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_linear_damping);
        FieldFunctionTuple* field_function_tuple_angular_damping=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_angular_damping,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_angular_damping,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_angular_damping,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_angular_damping,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_angular_damping);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_angular_damping);
        FieldFunctionTuple* field_function_tuple_gravity_factor=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_gravity_factor,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_gravity_factor,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_gravity_factor,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_gravity_factor,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_gravity_factor);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_gravity_factor);
        FieldFunctionTuple* field_function_tuple_linear_velocity=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_linear_velocity,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_linear_velocity,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_linear_velocity,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_linear_velocity,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_linear_velocity);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_linear_velocity);
        FieldFunctionTuple* field_function_tuple_angular_velocity=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::set_angular_velocity,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::get_angular_velocity,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldName_angular_velocity,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getFieldTypeName_angular_velocity,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::isArray_angular_velocity);
        REGISTER_FIELD_TO_MAP("RigidBodyComponent", field_function_tuple_angular_velocity);

        
        
        
        ClassFunctionTuple* class_function_tuple_RigidBodyComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::getRigidBodyComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeRigidBodyComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("RigidBodyComponent", class_function_tuple_RigidBodyComponent);
    }
namespace TypeWrappersRegister{
    void RigidBodyComponent()
    {
        TypeWrapperRegister_RigidBodyComponent();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

