@echo off
setlocal
cd /d "%~dp0" || exit /b 1
if exist bin\mtb_course.dll goto python
cmake -S . -B build -A x64 || goto failed
cmake --build build --config Release --target mtb_course || goto failed
if not exist bin mkdir bin
copy /Y build\Release\mtb_course.dll bin\ || goto failed
:python
py -3.12 -m venv .venv || goto failed
.venv\Scripts\python.exe -m pip install -r requirements.txt || goto failed
.venv\Scripts\python.exe -c "import ctypes, torch, numpy, onnx, onnxruntime, pathlib; ctypes.CDLL(str(pathlib.Path('bin/mtb_course.dll').resolve()))" || goto failed
echo Ready. Open Local AI and choose Train agent.
pause
exit /b 0
:failed
echo Setup failed. Check Python 3.12 x64, network access and the errors above.
pause
exit /b 1
