# Native JNI entry points are resolved by their exported JNI names.
# Keep application classes stable for future reflection-based diagnostics.
-keep class com.ps2recomp.sdk.** { *; }
