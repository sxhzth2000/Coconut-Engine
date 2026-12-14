#pragma once
#include "runtime\resource\res_type\components\camera_component.h"

namespace Coconut{
    class CameraComponent;
namespace Reflection{
namespace TypeFieldReflectionOparator{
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
    }
namespace TypeWrappersRegister{
    void CameraComponent()
    {
        TypeWrapperRegister_CameraComponent();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

