# writes the date and time of this build to ${OUT}; run at every build (see CMakeLists.txt)
string(TIMESTAMP NOW "%d/%m/%Y %H:%M:%S")
file(WRITE "${OUT}" "#define BUILD_STAMP \"${NOW}\"\n")
