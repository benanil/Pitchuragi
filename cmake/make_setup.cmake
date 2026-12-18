# Packs the installer: [stub][payload][u64 payload size LE]["PITCHPL1"]
# Usage: cmake -DSTUB=... -DPAYLOAD=... -DOUT=... -P make_setup.cmake
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
  COMMAND ${Python3_EXECUTABLE} -c
    "import sys;stub,pay,out=sys.argv[1:4];p=open(pay,'rb').read();open(out,'wb').write(open(stub,'rb').read()+p+len(p).to_bytes(8,'little')+b'PITCHPL1')"
    "${STUB}" "${PAYLOAD}" "${OUT}"
  RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "failed to pack installer")
endif()
