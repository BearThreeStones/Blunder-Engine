# Shader source files - copied to build output for runtime compilation by Slang
set(SHADER_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(SHADER_BINARY_DIR ${CMAKE_BINARY_DIR}/shaders)

file(MAKE_DIRECTORY ${SHADER_BINARY_DIR})

# List of Slang shader files to deploy
set(SHADER_CANDIDATES
    basic.slang
    pbr.slang
    pbr_skinned.slang
    grid.slang
    camera_gizmo.slang
    grid_line.slang
    shadow_depth.slang
    shadow_depth_skinned.slang
    ssao_generate.slang
    ssao_apply.slang
    dof.slang
    display_transform.slang
    volumetric_fog_common.slang
    volumetric_fog_density.slang
    volumetric_fog_scatter.slang
    volumetric_fog_integrate.slang
    volumetric_fog_composite.slang
    procedural_sky.slang
    sdfgi_cascade_common.slang
    sdfgi_cascade_clear.slang
    sdfgi_cascade_voxelize.slang
    sdfgi_cascade_jfa.slang
    sdfgi_cascade_finalize.slang
    sdfgi_cascade_inject.slang
    sdfgi_cascade_probes.slang
    sdfgi_cascade_slice_debug.slang
    pick_broad_phase.slang
    pick_prepass.slang
    navigate_gizmo.slang
    ui_overlay.slang
    line3d_ribbon.slang
    line3d_ribbon_lit.slang
)

# Keep the deploy target resilient to optional/missing shader sources.
set(SHADERS)
foreach(SHADER ${SHADER_CANDIDATES})
    if(EXISTS ${SHADER_SOURCE_DIR}/${SHADER})
        list(APPEND SHADERS ${SHADER})
    else()
        message(WARNING "Skipping missing shader source: ${SHADER_SOURCE_DIR}/${SHADER}")
    endif()
endforeach()

# Copy each shader to the build output directory
foreach(SHADER ${SHADERS})
    set(SHADER_OUTPUT ${SHADER_BINARY_DIR}/${SHADER})

    add_custom_command(
        OUTPUT ${SHADER_OUTPUT}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${SHADER_SOURCE_DIR}/${SHADER} ${SHADER_OUTPUT}
        DEPENDS ${SHADER_SOURCE_DIR}/${SHADER}
        COMMENT "Copying ${SHADER} to build output"
        VERBATIM
    )

    list(APPEND SHADER_OUTPUTS ${SHADER_OUTPUT})
endforeach()

add_custom_target(deploy_shaders ALL DEPENDS ${SHADER_OUTPUTS})
