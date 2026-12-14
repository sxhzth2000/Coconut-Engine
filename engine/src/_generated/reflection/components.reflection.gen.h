#pragma once
#include "runtime\resource\res_type\components\components.h"

namespace Coconut{
    class NameComponent;
    class TransformComponent;
    class VisibilityComponent;
    class CameraComponent;
    class LightComponent;
    class AmbientLightComponent;
    class PBRMaterialComponent;
namespace Reflection{
namespace TypeFieldReflectionOparator{
    class TypeNameComponentOperator{
    public:
        static const char* getClassName(){ return "NameComponent";}
        static void* constructorWithJson(const Json& json_context){
            NameComponent* ret_instance= new NameComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(NameComponent*)instance);
        }
        // base class
        static int getNameComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_name(){ return "name";}
        static const char* getFieldTypeName_name(){ return "std::string";}
        static void set_name(void* instance, void* field_value){ static_cast<NameComponent*>(instance)->name = *static_cast<std::string*>(field_value);}
        static void* get_name(void* instance){ return static_cast<void*>(&(static_cast<NameComponent*>(instance)->name));}
        static bool isArray_name(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_NameComponent(){
        FieldFunctionTuple* field_function_tuple_name=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeNameComponentOperator::set_name,
            &TypeFieldReflectionOparator::TypeNameComponentOperator::get_name,
            &TypeFieldReflectionOparator::TypeNameComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeNameComponentOperator::getFieldName_name,
            &TypeFieldReflectionOparator::TypeNameComponentOperator::getFieldTypeName_name,
            &TypeFieldReflectionOparator::TypeNameComponentOperator::isArray_name);
        REGISTER_FIELD_TO_MAP("NameComponent", field_function_tuple_name);

        
        
        
        ClassFunctionTuple* class_function_tuple_NameComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeNameComponentOperator::getNameComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeNameComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeNameComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("NameComponent", class_function_tuple_NameComponent);
    }namespace TypeFieldReflectionOparator{
    class TypeTransformComponentOperator{
    public:
        static const char* getClassName(){ return "TransformComponent";}
        static void* constructorWithJson(const Json& json_context){
            TransformComponent* ret_instance= new TransformComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(TransformComponent*)instance);
        }
        // base class
        static int getTransformComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_position(){ return "position";}
        static const char* getFieldTypeName_position(){ return "glm::vec3";}
        static void set_position(void* instance, void* field_value){ static_cast<TransformComponent*>(instance)->position = *static_cast<glm::vec3*>(field_value);}
        static void* get_position(void* instance){ return static_cast<void*>(&(static_cast<TransformComponent*>(instance)->position));}
        static bool isArray_position(){ return false; }
        static const char* getFieldName_rotation(){ return "rotation";}
        static const char* getFieldTypeName_rotation(){ return "glm::vec3";}
        static void set_rotation(void* instance, void* field_value){ static_cast<TransformComponent*>(instance)->rotation = *static_cast<glm::vec3*>(field_value);}
        static void* get_rotation(void* instance){ return static_cast<void*>(&(static_cast<TransformComponent*>(instance)->rotation));}
        static bool isArray_rotation(){ return false; }
        static const char* getFieldName_scale(){ return "scale";}
        static const char* getFieldTypeName_scale(){ return "glm::vec3";}
        static void set_scale(void* instance, void* field_value){ static_cast<TransformComponent*>(instance)->scale = *static_cast<glm::vec3*>(field_value);}
        static void* get_scale(void* instance){ return static_cast<void*>(&(static_cast<TransformComponent*>(instance)->scale));}
        static bool isArray_scale(){ return false; }
        static const char* getFieldName_source_matrix(){ return "source_matrix";}
        static const char* getFieldTypeName_source_matrix(){ return "glm::mat4";}
        static void set_source_matrix(void* instance, void* field_value){ static_cast<TransformComponent*>(instance)->source_matrix = *static_cast<glm::mat4*>(field_value);}
        static void* get_source_matrix(void* instance){ return static_cast<void*>(&(static_cast<TransformComponent*>(instance)->source_matrix));}
        static bool isArray_source_matrix(){ return false; }
        static const char* getFieldName_use_source_matrix(){ return "use_source_matrix";}
        static const char* getFieldTypeName_use_source_matrix(){ return "bool";}
        static void set_use_source_matrix(void* instance, void* field_value){ static_cast<TransformComponent*>(instance)->use_source_matrix = *static_cast<bool*>(field_value);}
        static void* get_use_source_matrix(void* instance){ return static_cast<void*>(&(static_cast<TransformComponent*>(instance)->use_source_matrix));}
        static bool isArray_use_source_matrix(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_TransformComponent(){
        FieldFunctionTuple* field_function_tuple_position=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::set_position,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::get_position,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldName_position,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldTypeName_position,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::isArray_position);
        REGISTER_FIELD_TO_MAP("TransformComponent", field_function_tuple_position);
        FieldFunctionTuple* field_function_tuple_rotation=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::set_rotation,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::get_rotation,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldName_rotation,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldTypeName_rotation,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::isArray_rotation);
        REGISTER_FIELD_TO_MAP("TransformComponent", field_function_tuple_rotation);
        FieldFunctionTuple* field_function_tuple_scale=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::set_scale,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::get_scale,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldName_scale,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldTypeName_scale,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::isArray_scale);
        REGISTER_FIELD_TO_MAP("TransformComponent", field_function_tuple_scale);
        FieldFunctionTuple* field_function_tuple_source_matrix=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::set_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::get_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldName_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldTypeName_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::isArray_source_matrix);
        REGISTER_FIELD_TO_MAP("TransformComponent", field_function_tuple_source_matrix);
        FieldFunctionTuple* field_function_tuple_use_source_matrix=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::set_use_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::get_use_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldName_use_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldTypeName_use_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::isArray_use_source_matrix);
        REGISTER_FIELD_TO_MAP("TransformComponent", field_function_tuple_use_source_matrix);

        
        
        
        ClassFunctionTuple* class_function_tuple_TransformComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getTransformComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("TransformComponent", class_function_tuple_TransformComponent);
    }namespace TypeFieldReflectionOparator{
    class TypeVisibilityComponentOperator{
    public:
        static const char* getClassName(){ return "VisibilityComponent";}
        static void* constructorWithJson(const Json& json_context){
            VisibilityComponent* ret_instance= new VisibilityComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(VisibilityComponent*)instance);
        }
        // base class
        static int getVisibilityComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_visible(){ return "visible";}
        static const char* getFieldTypeName_visible(){ return "bool";}
        static void set_visible(void* instance, void* field_value){ static_cast<VisibilityComponent*>(instance)->visible = *static_cast<bool*>(field_value);}
        static void* get_visible(void* instance){ return static_cast<void*>(&(static_cast<VisibilityComponent*>(instance)->visible));}
        static bool isArray_visible(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_VisibilityComponent(){
        FieldFunctionTuple* field_function_tuple_visible=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::set_visible,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::get_visible,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::getFieldName_visible,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::getFieldTypeName_visible,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::isArray_visible);
        REGISTER_FIELD_TO_MAP("VisibilityComponent", field_function_tuple_visible);

        
        
        
        ClassFunctionTuple* class_function_tuple_VisibilityComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::getVisibilityComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("VisibilityComponent", class_function_tuple_VisibilityComponent);
    }namespace TypeFieldReflectionOparator{
    class TypeCameraComponentOperator{
    public:
        static const char* getClassName(){ return "CameraComponent";}
        static void* constructorWithJson(const Json& json_context){
            CameraComponent* ret_instance= new CameraComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(CameraComponent*)instance);
        }
        // base class
        static int getCameraComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_fov_degrees(){ return "fov_degrees";}
        static const char* getFieldTypeName_fov_degrees(){ return "float";}
        static void set_fov_degrees(void* instance, void* field_value){ static_cast<CameraComponent*>(instance)->fov_degrees = *static_cast<float*>(field_value);}
        static void* get_fov_degrees(void* instance){ return static_cast<void*>(&(static_cast<CameraComponent*>(instance)->fov_degrees));}
        static bool isArray_fov_degrees(){ return false; }
        static const char* getFieldName_near_plane(){ return "near_plane";}
        static const char* getFieldTypeName_near_plane(){ return "float";}
        static void set_near_plane(void* instance, void* field_value){ static_cast<CameraComponent*>(instance)->near_plane = *static_cast<float*>(field_value);}
        static void* get_near_plane(void* instance){ return static_cast<void*>(&(static_cast<CameraComponent*>(instance)->near_plane));}
        static bool isArray_near_plane(){ return false; }
        static const char* getFieldName_far_plane(){ return "far_plane";}
        static const char* getFieldTypeName_far_plane(){ return "float";}
        static void set_far_plane(void* instance, void* field_value){ static_cast<CameraComponent*>(instance)->far_plane = *static_cast<float*>(field_value);}
        static void* get_far_plane(void* instance){ return static_cast<void*>(&(static_cast<CameraComponent*>(instance)->far_plane));}
        static bool isArray_far_plane(){ return false; }
        static const char* getFieldName_move_speed(){ return "move_speed";}
        static const char* getFieldTypeName_move_speed(){ return "float";}
        static void set_move_speed(void* instance, void* field_value){ static_cast<CameraComponent*>(instance)->move_speed = *static_cast<float*>(field_value);}
        static void* get_move_speed(void* instance){ return static_cast<void*>(&(static_cast<CameraComponent*>(instance)->move_speed));}
        static bool isArray_move_speed(){ return false; }
        static const char* getFieldName_mouse_sensitivity(){ return "mouse_sensitivity";}
        static const char* getFieldTypeName_mouse_sensitivity(){ return "float";}
        static void set_mouse_sensitivity(void* instance, void* field_value){ static_cast<CameraComponent*>(instance)->mouse_sensitivity = *static_cast<float*>(field_value);}
        static void* get_mouse_sensitivity(void* instance){ return static_cast<void*>(&(static_cast<CameraComponent*>(instance)->mouse_sensitivity));}
        static bool isArray_mouse_sensitivity(){ return false; }
        static const char* getFieldName_boost_multiplier(){ return "boost_multiplier";}
        static const char* getFieldTypeName_boost_multiplier(){ return "float";}
        static void set_boost_multiplier(void* instance, void* field_value){ static_cast<CameraComponent*>(instance)->boost_multiplier = *static_cast<float*>(field_value);}
        static void* get_boost_multiplier(void* instance){ return static_cast<void*>(&(static_cast<CameraComponent*>(instance)->boost_multiplier));}
        static bool isArray_boost_multiplier(){ return false; }
        static const char* getFieldName_computed_eye(){ return "computed_eye";}
        static const char* getFieldTypeName_computed_eye(){ return "glm::vec3";}
        static void set_computed_eye(void* instance, void* field_value){ static_cast<CameraComponent*>(instance)->computed_eye = *static_cast<glm::vec3*>(field_value);}
        static void* get_computed_eye(void* instance){ return static_cast<void*>(&(static_cast<CameraComponent*>(instance)->computed_eye));}
        static bool isArray_computed_eye(){ return false; }
        static const char* getFieldName_view_matrix(){ return "view_matrix";}
        static const char* getFieldTypeName_view_matrix(){ return "glm::mat4";}
        static void set_view_matrix(void* instance, void* field_value){ static_cast<CameraComponent*>(instance)->view_matrix = *static_cast<glm::mat4*>(field_value);}
        static void* get_view_matrix(void* instance){ return static_cast<void*>(&(static_cast<CameraComponent*>(instance)->view_matrix));}
        static bool isArray_view_matrix(){ return false; }
        static const char* getFieldName_projection_matrix(){ return "projection_matrix";}
        static const char* getFieldTypeName_projection_matrix(){ return "glm::mat4";}
        static void set_projection_matrix(void* instance, void* field_value){ static_cast<CameraComponent*>(instance)->projection_matrix = *static_cast<glm::mat4*>(field_value);}
        static void* get_projection_matrix(void* instance){ return static_cast<void*>(&(static_cast<CameraComponent*>(instance)->projection_matrix));}
        static bool isArray_projection_matrix(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_CameraComponent(){
        FieldFunctionTuple* field_function_tuple_fov_degrees=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::set_fov_degrees,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::get_fov_degrees,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldName_fov_degrees,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldTypeName_fov_degrees,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::isArray_fov_degrees);
        REGISTER_FIELD_TO_MAP("CameraComponent", field_function_tuple_fov_degrees);
        FieldFunctionTuple* field_function_tuple_near_plane=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::set_near_plane,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::get_near_plane,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldName_near_plane,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldTypeName_near_plane,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::isArray_near_plane);
        REGISTER_FIELD_TO_MAP("CameraComponent", field_function_tuple_near_plane);
        FieldFunctionTuple* field_function_tuple_far_plane=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::set_far_plane,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::get_far_plane,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldName_far_plane,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldTypeName_far_plane,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::isArray_far_plane);
        REGISTER_FIELD_TO_MAP("CameraComponent", field_function_tuple_far_plane);
        FieldFunctionTuple* field_function_tuple_move_speed=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::set_move_speed,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::get_move_speed,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldName_move_speed,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldTypeName_move_speed,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::isArray_move_speed);
        REGISTER_FIELD_TO_MAP("CameraComponent", field_function_tuple_move_speed);
        FieldFunctionTuple* field_function_tuple_mouse_sensitivity=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::set_mouse_sensitivity,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::get_mouse_sensitivity,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldName_mouse_sensitivity,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldTypeName_mouse_sensitivity,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::isArray_mouse_sensitivity);
        REGISTER_FIELD_TO_MAP("CameraComponent", field_function_tuple_mouse_sensitivity);
        FieldFunctionTuple* field_function_tuple_boost_multiplier=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::set_boost_multiplier,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::get_boost_multiplier,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldName_boost_multiplier,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldTypeName_boost_multiplier,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::isArray_boost_multiplier);
        REGISTER_FIELD_TO_MAP("CameraComponent", field_function_tuple_boost_multiplier);
        FieldFunctionTuple* field_function_tuple_computed_eye=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::set_computed_eye,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::get_computed_eye,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldName_computed_eye,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldTypeName_computed_eye,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::isArray_computed_eye);
        REGISTER_FIELD_TO_MAP("CameraComponent", field_function_tuple_computed_eye);
        FieldFunctionTuple* field_function_tuple_view_matrix=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::set_view_matrix,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::get_view_matrix,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldName_view_matrix,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldTypeName_view_matrix,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::isArray_view_matrix);
        REGISTER_FIELD_TO_MAP("CameraComponent", field_function_tuple_view_matrix);
        FieldFunctionTuple* field_function_tuple_projection_matrix=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::set_projection_matrix,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::get_projection_matrix,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldName_projection_matrix,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getFieldTypeName_projection_matrix,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::isArray_projection_matrix);
        REGISTER_FIELD_TO_MAP("CameraComponent", field_function_tuple_projection_matrix);

        
        
        
        ClassFunctionTuple* class_function_tuple_CameraComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::getCameraComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeCameraComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("CameraComponent", class_function_tuple_CameraComponent);
    }namespace TypeFieldReflectionOparator{
    class TypeLightComponentOperator{
    public:
        static const char* getClassName(){ return "LightComponent";}
        static void* constructorWithJson(const Json& json_context){
            LightComponent* ret_instance= new LightComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(LightComponent*)instance);
        }
        // base class
        static int getLightComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_type(){ return "type";}
        static const char* getFieldTypeName_type(){ return "Coconut::LightType";}
        static void set_type(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->type = *static_cast<Coconut::LightType*>(field_value);}
        static void* get_type(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->type));}
        static bool isArray_type(){ return false; }
        static const char* getFieldName_color(){ return "color";}
        static const char* getFieldTypeName_color(){ return "glm::vec3";}
        static void set_color(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->color = *static_cast<glm::vec3*>(field_value);}
        static void* get_color(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->color));}
        static bool isArray_color(){ return false; }
        static const char* getFieldName_intensity(){ return "intensity";}
        static const char* getFieldTypeName_intensity(){ return "float";}
        static void set_intensity(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->intensity = *static_cast<float*>(field_value);}
        static void* get_intensity(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->intensity));}
        static bool isArray_intensity(){ return false; }
        static const char* getFieldName_direction(){ return "direction";}
        static const char* getFieldTypeName_direction(){ return "glm::vec3";}
        static void set_direction(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->direction = *static_cast<glm::vec3*>(field_value);}
        static void* get_direction(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->direction));}
        static bool isArray_direction(){ return false; }
        static const char* getFieldName_position(){ return "position";}
        static const char* getFieldTypeName_position(){ return "glm::vec3";}
        static void set_position(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->position = *static_cast<glm::vec3*>(field_value);}
        static void* get_position(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->position));}
        static bool isArray_position(){ return false; }
        static const char* getFieldName_range(){ return "range";}
        static const char* getFieldTypeName_range(){ return "float";}
        static void set_range(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->range = *static_cast<float*>(field_value);}
        static void* get_range(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->range));}
        static bool isArray_range(){ return false; }
        static const char* getFieldName_enabled(){ return "enabled";}
        static const char* getFieldTypeName_enabled(){ return "bool";}
        static void set_enabled(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->enabled = *static_cast<bool*>(field_value);}
        static void* get_enabled(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->enabled));}
        static bool isArray_enabled(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_LightComponent(){
        FieldFunctionTuple* field_function_tuple_type=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_type,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_type,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_type,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_type,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_type);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_type);
        FieldFunctionTuple* field_function_tuple_color=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_color,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_color,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_color,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_color,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_color);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_color);
        FieldFunctionTuple* field_function_tuple_intensity=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_intensity,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_intensity,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_intensity,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_intensity,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_intensity);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_intensity);
        FieldFunctionTuple* field_function_tuple_direction=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_direction,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_direction,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_direction,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_direction,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_direction);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_direction);
        FieldFunctionTuple* field_function_tuple_position=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_position,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_position,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_position,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_position,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_position);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_position);
        FieldFunctionTuple* field_function_tuple_range=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_range,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_range,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_range,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_range,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_range);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_range);
        FieldFunctionTuple* field_function_tuple_enabled=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_enabled,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_enabled,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_enabled,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_enabled,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_enabled);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_enabled);

        
        
        
        ClassFunctionTuple* class_function_tuple_LightComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getLightComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("LightComponent", class_function_tuple_LightComponent);
    }namespace TypeFieldReflectionOparator{
    class TypeAmbientLightComponentOperator{
    public:
        static const char* getClassName(){ return "AmbientLightComponent";}
        static void* constructorWithJson(const Json& json_context){
            AmbientLightComponent* ret_instance= new AmbientLightComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(AmbientLightComponent*)instance);
        }
        // base class
        static int getAmbientLightComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_color(){ return "color";}
        static const char* getFieldTypeName_color(){ return "glm::vec3";}
        static void set_color(void* instance, void* field_value){ static_cast<AmbientLightComponent*>(instance)->color = *static_cast<glm::vec3*>(field_value);}
        static void* get_color(void* instance){ return static_cast<void*>(&(static_cast<AmbientLightComponent*>(instance)->color));}
        static bool isArray_color(){ return false; }
        static const char* getFieldName_intensity(){ return "intensity";}
        static const char* getFieldTypeName_intensity(){ return "float";}
        static void set_intensity(void* instance, void* field_value){ static_cast<AmbientLightComponent*>(instance)->intensity = *static_cast<float*>(field_value);}
        static void* get_intensity(void* instance){ return static_cast<void*>(&(static_cast<AmbientLightComponent*>(instance)->intensity));}
        static bool isArray_intensity(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_AmbientLightComponent(){
        FieldFunctionTuple* field_function_tuple_color=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::set_color,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::get_color,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getFieldName_color,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getFieldTypeName_color,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::isArray_color);
        REGISTER_FIELD_TO_MAP("AmbientLightComponent", field_function_tuple_color);
        FieldFunctionTuple* field_function_tuple_intensity=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::set_intensity,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::get_intensity,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getFieldName_intensity,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getFieldTypeName_intensity,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::isArray_intensity);
        REGISTER_FIELD_TO_MAP("AmbientLightComponent", field_function_tuple_intensity);

        
        
        
        ClassFunctionTuple* class_function_tuple_AmbientLightComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getAmbientLightComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("AmbientLightComponent", class_function_tuple_AmbientLightComponent);
    }namespace TypeFieldReflectionOparator{
    class TypePBRMaterialComponentOperator{
    public:
        static const char* getClassName(){ return "PBRMaterialComponent";}
        static void* constructorWithJson(const Json& json_context){
            PBRMaterialComponent* ret_instance= new PBRMaterialComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(PBRMaterialComponent*)instance);
        }
        // base class
        static int getPBRMaterialComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_base_color_factor(){ return "base_color_factor";}
        static const char* getFieldTypeName_base_color_factor(){ return "glm::vec4";}
        static void set_base_color_factor(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->base_color_factor = *static_cast<glm::vec4*>(field_value);}
        static void* get_base_color_factor(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->base_color_factor));}
        static bool isArray_base_color_factor(){ return false; }
        static const char* getFieldName_emissive_factor(){ return "emissive_factor";}
        static const char* getFieldTypeName_emissive_factor(){ return "glm::vec3";}
        static void set_emissive_factor(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->emissive_factor = *static_cast<glm::vec3*>(field_value);}
        static void* get_emissive_factor(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->emissive_factor));}
        static bool isArray_emissive_factor(){ return false; }
        static const char* getFieldName_metallic_factor(){ return "metallic_factor";}
        static const char* getFieldTypeName_metallic_factor(){ return "float";}
        static void set_metallic_factor(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->metallic_factor = *static_cast<float*>(field_value);}
        static void* get_metallic_factor(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->metallic_factor));}
        static bool isArray_metallic_factor(){ return false; }
        static const char* getFieldName_roughness_factor(){ return "roughness_factor";}
        static const char* getFieldTypeName_roughness_factor(){ return "float";}
        static void set_roughness_factor(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->roughness_factor = *static_cast<float*>(field_value);}
        static void* get_roughness_factor(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->roughness_factor));}
        static bool isArray_roughness_factor(){ return false; }
        static const char* getFieldName_normal_scale(){ return "normal_scale";}
        static const char* getFieldTypeName_normal_scale(){ return "float";}
        static void set_normal_scale(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->normal_scale = *static_cast<float*>(field_value);}
        static void* get_normal_scale(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->normal_scale));}
        static bool isArray_normal_scale(){ return false; }
        static const char* getFieldName_occlusion_strength(){ return "occlusion_strength";}
        static const char* getFieldTypeName_occlusion_strength(){ return "float";}
        static void set_occlusion_strength(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->occlusion_strength = *static_cast<float*>(field_value);}
        static void* get_occlusion_strength(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->occlusion_strength));}
        static bool isArray_occlusion_strength(){ return false; }
        static const char* getFieldName_alpha_cutoff(){ return "alpha_cutoff";}
        static const char* getFieldTypeName_alpha_cutoff(){ return "float";}
        static void set_alpha_cutoff(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->alpha_cutoff = *static_cast<float*>(field_value);}
        static void* get_alpha_cutoff(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->alpha_cutoff));}
        static bool isArray_alpha_cutoff(){ return false; }
        static const char* getFieldName_alpha_mode(){ return "alpha_mode";}
        static const char* getFieldTypeName_alpha_mode(){ return "uint32_t";}
        static void set_alpha_mode(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->alpha_mode = *static_cast<uint32_t*>(field_value);}
        static void* get_alpha_mode(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->alpha_mode));}
        static bool isArray_alpha_mode(){ return false; }
        static const char* getFieldName_double_sided(){ return "double_sided";}
        static const char* getFieldTypeName_double_sided(){ return "bool";}
        static void set_double_sided(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->double_sided = *static_cast<bool*>(field_value);}
        static void* get_double_sided(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->double_sided));}
        static bool isArray_double_sided(){ return false; }
        static const char* getFieldName_has_alpha_texture(){ return "has_alpha_texture";}
        static const char* getFieldTypeName_has_alpha_texture(){ return "bool";}
        static void set_has_alpha_texture(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->has_alpha_texture = *static_cast<bool*>(field_value);}
        static void* get_has_alpha_texture(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->has_alpha_texture));}
        static bool isArray_has_alpha_texture(){ return false; }
        static const char* getFieldName_dirty(){ return "dirty";}
        static const char* getFieldTypeName_dirty(){ return "bool";}
        static void set_dirty(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->dirty = *static_cast<bool*>(field_value);}
        static void* get_dirty(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->dirty));}
        static bool isArray_dirty(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_PBRMaterialComponent(){
        FieldFunctionTuple* field_function_tuple_base_color_factor=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_base_color_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_base_color_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_base_color_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_base_color_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_base_color_factor);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_base_color_factor);
        FieldFunctionTuple* field_function_tuple_emissive_factor=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_emissive_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_emissive_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_emissive_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_emissive_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_emissive_factor);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_emissive_factor);
        FieldFunctionTuple* field_function_tuple_metallic_factor=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_metallic_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_metallic_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_metallic_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_metallic_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_metallic_factor);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_metallic_factor);
        FieldFunctionTuple* field_function_tuple_roughness_factor=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_roughness_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_roughness_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_roughness_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_roughness_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_roughness_factor);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_roughness_factor);
        FieldFunctionTuple* field_function_tuple_normal_scale=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_normal_scale,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_normal_scale,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_normal_scale,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_normal_scale,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_normal_scale);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_normal_scale);
        FieldFunctionTuple* field_function_tuple_occlusion_strength=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_occlusion_strength,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_occlusion_strength,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_occlusion_strength,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_occlusion_strength,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_occlusion_strength);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_occlusion_strength);
        FieldFunctionTuple* field_function_tuple_alpha_cutoff=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_alpha_cutoff,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_alpha_cutoff,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_alpha_cutoff,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_alpha_cutoff,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_alpha_cutoff);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_alpha_cutoff);
        FieldFunctionTuple* field_function_tuple_alpha_mode=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_alpha_mode,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_alpha_mode,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_alpha_mode,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_alpha_mode,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_alpha_mode);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_alpha_mode);
        FieldFunctionTuple* field_function_tuple_double_sided=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_double_sided,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_double_sided,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_double_sided,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_double_sided,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_double_sided);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_double_sided);
        FieldFunctionTuple* field_function_tuple_has_alpha_texture=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_has_alpha_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_has_alpha_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_has_alpha_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_has_alpha_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_has_alpha_texture);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_has_alpha_texture);
        FieldFunctionTuple* field_function_tuple_dirty=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_dirty,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_dirty,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_dirty,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_dirty,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_dirty);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_dirty);

        
        
        
        ClassFunctionTuple* class_function_tuple_PBRMaterialComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getPBRMaterialComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("PBRMaterialComponent", class_function_tuple_PBRMaterialComponent);
    }
namespace TypeWrappersRegister{
    void Components()
    {
        TypeWrapperRegister_NameComponent();
    TypeWrapperRegister_TransformComponent();
    TypeWrapperRegister_VisibilityComponent();
    TypeWrapperRegister_CameraComponent();
    TypeWrapperRegister_LightComponent();
    TypeWrapperRegister_AmbientLightComponent();
    TypeWrapperRegister_PBRMaterialComponent();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

