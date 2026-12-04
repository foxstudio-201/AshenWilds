# raylib 5.5 leaves the bind transform in place for single-key glTF channels.
# A constant channel is still an authored transform for the entire action.
file(READ "${raylib_SOURCE_DIR}/src/rmodels.c" models)
set(marker "    // Input and output should have the same count")
string(FIND "${models}" "${marker}" marker_offset)
if(marker_offset EQUAL -1)
    message(FATAL_ERROR "Unrecognized raylib glTF animation sampler")
endif()
string(REPLACE "${marker}" [=[    if (input->count == 1)
    {
        const cgltf_size index = interpolationType == cgltf_interpolation_type_cubic_spline ? 1 : 0;
        float value[4];
        if (output->component_type != cgltf_component_type_r_32f ||
            (output->type != cgltf_type_vec3 && output->type != cgltf_type_vec4) ||
            !cgltf_accessor_read_float(output, index, value, cgltf_num_components(output->type))) return false;
        if (output->type == cgltf_type_vec3) *(Vector3 *)data = (Vector3){ value[0], value[1], value[2] };
        else *(Quaternion *)data = (Quaternion){ value[0], value[1], value[2], value[3] };
        return true;
    }]=] models "${models}")
if(WIN32)
    string(REPLACE "instancesVboId = rlLoadVertexBuffer(instanceTransforms, instances*sizeof(float16), false);"
        "instancesVboId = ashenStreamInstances(instanceTransforms, instances*sizeof(float16));" models "${models}")
    string(REPLACE "rlUnloadVertexBuffer(instancesVboId);" "" models "${models}")
    set(models "extern unsigned int ashenStreamInstances(const void*, int);\n${models}")
endif()
set(models_file "${CMAKE_CURRENT_BINARY_DIR}/raylib-models/rmodels.c")
file(CONFIGURE OUTPUT "${models_file}" CONTENT "@models@" @ONLY)
get_target_property(sources raylib SOURCES)
list(REMOVE_ITEM sources rmodels.c)
set_property(TARGET raylib PROPERTY SOURCES "${sources};${models_file}")
target_include_directories(raylib PRIVATE "${raylib_SOURCE_DIR}/src")
