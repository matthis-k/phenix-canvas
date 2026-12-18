# Compose platform sources without putting plugin classes in the app tree.
function(phenix_stage_android_overlay source destination)
    file(GLOB_RECURSE assets CONFIGURE_DEPENDS RELATIVE "${source}" "${source}/*")
    foreach(asset IN LISTS assets)
        configure_file("${source}/${asset}" "${destination}/${asset}" COPYONLY)
    endforeach()
endfunction()
