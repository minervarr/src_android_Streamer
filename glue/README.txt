Working copy of the Android glue of the Vulkan canvas engine, taken from test_VkCanvasLbLaw/glue/android
(recipe: doc_VkCanvasLbLaw/recipes/RECIPE_ANDROID.tex). It belongs to THIS platform repository, not to src_Streamer:
  - android_platform.cc/.hh, orientation, fullscreen.hh, jni_util.hh: compiled/included by src_Streamer's gui through
    STREAMER_GLUE_ANDROID_DIR (set in ../CMakeLists.txt); only android_platform.cc is compiled.
  - app_shell/: the Host (app_shell_android) and, in app_shell/java, AppShellActivity.java, added to Gradle srcDirs.
Edit freely for this app; do not edit the originals.
