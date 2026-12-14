#pragma once
#include "runtime\resource\res_type\components\name_component.h"

namespace Coconut{
    class NameComponent;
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
    }
namespace TypeWrappersRegister{
    void NameComponent()
    {
        TypeWrapperRegister_NameComponent();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

