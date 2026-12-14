#pragma once
#include "runtime\resource\res_type\components\reflection_test_component.h"

namespace Coconut{
    class ReflectionTestComponent;
namespace Reflection{
namespace TypeFieldReflectionOparator{
    class TypeReflectionTestComponentOperator{
    public:
        static const char* getClassName(){ return "ReflectionTestComponent";}
        static void* constructorWithJson(const Json& json_context){
            ReflectionTestComponent* ret_instance= new ReflectionTestComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(ReflectionTestComponent*)instance);
        }
        // base class
        static int getReflectionTestComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_float_value(){ return "float_value";}
        static const char* getFieldTypeName_float_value(){ return "float";}
        static void set_float_value(void* instance, void* field_value){ static_cast<ReflectionTestComponent*>(instance)->float_value = *static_cast<float*>(field_value);}
        static void* get_float_value(void* instance){ return static_cast<void*>(&(static_cast<ReflectionTestComponent*>(instance)->float_value));}
        static bool isArray_float_value(){ return false; }
        static const char* getFieldName_int_value(){ return "int_value";}
        static const char* getFieldTypeName_int_value(){ return "int";}
        static void set_int_value(void* instance, void* field_value){ static_cast<ReflectionTestComponent*>(instance)->int_value = *static_cast<int*>(field_value);}
        static void* get_int_value(void* instance){ return static_cast<void*>(&(static_cast<ReflectionTestComponent*>(instance)->int_value));}
        static bool isArray_int_value(){ return false; }
        static const char* getFieldName_uint_value(){ return "uint_value";}
        static const char* getFieldTypeName_uint_value(){ return "uint32_t";}
        static void set_uint_value(void* instance, void* field_value){ static_cast<ReflectionTestComponent*>(instance)->uint_value = *static_cast<uint32_t*>(field_value);}
        static void* get_uint_value(void* instance){ return static_cast<void*>(&(static_cast<ReflectionTestComponent*>(instance)->uint_value));}
        static bool isArray_uint_value(){ return false; }
        static const char* getFieldName_bool_value(){ return "bool_value";}
        static const char* getFieldTypeName_bool_value(){ return "bool";}
        static void set_bool_value(void* instance, void* field_value){ static_cast<ReflectionTestComponent*>(instance)->bool_value = *static_cast<bool*>(field_value);}
        static void* get_bool_value(void* instance){ return static_cast<void*>(&(static_cast<ReflectionTestComponent*>(instance)->bool_value));}
        static bool isArray_bool_value(){ return false; }
        static const char* getFieldName_text_value(){ return "text_value";}
        static const char* getFieldTypeName_text_value(){ return "std::string";}
        static void set_text_value(void* instance, void* field_value){ static_cast<ReflectionTestComponent*>(instance)->text_value = *static_cast<std::string*>(field_value);}
        static void* get_text_value(void* instance){ return static_cast<void*>(&(static_cast<ReflectionTestComponent*>(instance)->text_value));}
        static bool isArray_text_value(){ return false; }
        static const char* getFieldName_vec2_value(){ return "vec2_value";}
        static const char* getFieldTypeName_vec2_value(){ return "glm::vec2";}
        static void set_vec2_value(void* instance, void* field_value){ static_cast<ReflectionTestComponent*>(instance)->vec2_value = *static_cast<glm::vec2*>(field_value);}
        static void* get_vec2_value(void* instance){ return static_cast<void*>(&(static_cast<ReflectionTestComponent*>(instance)->vec2_value));}
        static bool isArray_vec2_value(){ return false; }
        static const char* getFieldName_vec3_value(){ return "vec3_value";}
        static const char* getFieldTypeName_vec3_value(){ return "glm::vec3";}
        static void set_vec3_value(void* instance, void* field_value){ static_cast<ReflectionTestComponent*>(instance)->vec3_value = *static_cast<glm::vec3*>(field_value);}
        static void* get_vec3_value(void* instance){ return static_cast<void*>(&(static_cast<ReflectionTestComponent*>(instance)->vec3_value));}
        static bool isArray_vec3_value(){ return false; }
        static const char* getFieldName_vec4_value(){ return "vec4_value";}
        static const char* getFieldTypeName_vec4_value(){ return "glm::vec4";}
        static void set_vec4_value(void* instance, void* field_value){ static_cast<ReflectionTestComponent*>(instance)->vec4_value = *static_cast<glm::vec4*>(field_value);}
        static void* get_vec4_value(void* instance){ return static_cast<void*>(&(static_cast<ReflectionTestComponent*>(instance)->vec4_value));}
        static bool isArray_vec4_value(){ return false; }
        static const char* getFieldName_mode(){ return "mode";}
        static const char* getFieldTypeName_mode(){ return "Coconut::ReflectionTestMode";}
        static void set_mode(void* instance, void* field_value){ static_cast<ReflectionTestComponent*>(instance)->mode = *static_cast<Coconut::ReflectionTestMode*>(field_value);}
        static void* get_mode(void* instance){ return static_cast<void*>(&(static_cast<ReflectionTestComponent*>(instance)->mode));}
        static bool isArray_mode(){ return false; }
        static const char* getFieldName_double_value(){ return "double_value";}
        static const char* getFieldTypeName_double_value(){ return "double";}
        static void set_double_value(void* instance, void* field_value){ static_cast<ReflectionTestComponent*>(instance)->double_value = *static_cast<double*>(field_value);}
        static void* get_double_value(void* instance){ return static_cast<void*>(&(static_cast<ReflectionTestComponent*>(instance)->double_value));}
        static bool isArray_double_value(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_ReflectionTestComponent(){
        FieldFunctionTuple* field_function_tuple_float_value=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::set_float_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::get_float_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldName_float_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldTypeName_float_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::isArray_float_value);
        REGISTER_FIELD_TO_MAP("ReflectionTestComponent", field_function_tuple_float_value);
        FieldFunctionTuple* field_function_tuple_int_value=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::set_int_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::get_int_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldName_int_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldTypeName_int_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::isArray_int_value);
        REGISTER_FIELD_TO_MAP("ReflectionTestComponent", field_function_tuple_int_value);
        FieldFunctionTuple* field_function_tuple_uint_value=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::set_uint_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::get_uint_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldName_uint_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldTypeName_uint_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::isArray_uint_value);
        REGISTER_FIELD_TO_MAP("ReflectionTestComponent", field_function_tuple_uint_value);
        FieldFunctionTuple* field_function_tuple_bool_value=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::set_bool_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::get_bool_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldName_bool_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldTypeName_bool_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::isArray_bool_value);
        REGISTER_FIELD_TO_MAP("ReflectionTestComponent", field_function_tuple_bool_value);
        FieldFunctionTuple* field_function_tuple_text_value=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::set_text_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::get_text_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldName_text_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldTypeName_text_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::isArray_text_value);
        REGISTER_FIELD_TO_MAP("ReflectionTestComponent", field_function_tuple_text_value);
        FieldFunctionTuple* field_function_tuple_vec2_value=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::set_vec2_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::get_vec2_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldName_vec2_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldTypeName_vec2_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::isArray_vec2_value);
        REGISTER_FIELD_TO_MAP("ReflectionTestComponent", field_function_tuple_vec2_value);
        FieldFunctionTuple* field_function_tuple_vec3_value=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::set_vec3_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::get_vec3_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldName_vec3_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldTypeName_vec3_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::isArray_vec3_value);
        REGISTER_FIELD_TO_MAP("ReflectionTestComponent", field_function_tuple_vec3_value);
        FieldFunctionTuple* field_function_tuple_vec4_value=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::set_vec4_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::get_vec4_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldName_vec4_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldTypeName_vec4_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::isArray_vec4_value);
        REGISTER_FIELD_TO_MAP("ReflectionTestComponent", field_function_tuple_vec4_value);
        FieldFunctionTuple* field_function_tuple_mode=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::set_mode,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::get_mode,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldName_mode,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldTypeName_mode,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::isArray_mode);
        REGISTER_FIELD_TO_MAP("ReflectionTestComponent", field_function_tuple_mode);
        FieldFunctionTuple* field_function_tuple_double_value=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::set_double_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::get_double_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldName_double_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getFieldTypeName_double_value,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::isArray_double_value);
        REGISTER_FIELD_TO_MAP("ReflectionTestComponent", field_function_tuple_double_value);

        
        
        
        ClassFunctionTuple* class_function_tuple_ReflectionTestComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::getReflectionTestComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeReflectionTestComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("ReflectionTestComponent", class_function_tuple_ReflectionTestComponent);
    }
namespace TypeWrappersRegister{
    void ReflectionTestComponent()
    {
        TypeWrapperRegister_ReflectionTestComponent();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

