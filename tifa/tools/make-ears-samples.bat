@echo off
rem Makes the sample recordings the ears' speech test listens to (iteration 12),
rem with Piper: a few of her phrases, something that is none of them, and her
rem name (iteration 14). Then:
rem     set TIFA_VOSK_MODEL=C:\vosk\vosk-model-small-en-us-0.15
rem     set TIFA_EARS_SAMPLES=C:\tifa-samples
rem     build\Release\tifa_speech_tests.exe
rem usage: make-ears-samples.bat <piper.exe> <voice .onnx> <out folder>
rem (The three-in-one recording the test also wants, three.wav, is made by the
rem .sh version with Python; without it that part of the test says so and is skipped.)
setlocal
if "%~3"=="" goto usage
if not exist "%~3" mkdir "%~3"
echo careful, that is hot| "%~1" --model "%~2" --output_file "%~3\careful-that-is-hot.wav"
echo stop| "%~1" --model "%~2" --output_file "%~3\stop.wav"
echo help me please| "%~1" --model "%~2" --output_file "%~3\help-me-please.wav"
echo the weather is lovely today| "%~1" --model "%~2" --output_file "%~3\the-weather-is-lovely-today.wav"
echo come here Tifa| "%~1" --model "%~2" --output_file "%~3\come-here-tifa.wav"
rem Her name (iteration 14): alone, and before a phrase.
echo Tifa| "%~1" --model "%~2" --output_file "%~3\tifa.wav"
echo Tifa, come here| "%~1" --model "%~2" --output_file "%~3\tifa-come-here.wav"
echo made the ears' samples in %~3
exit /b 0
:usage
echo usage: make-ears-samples.bat ^<piper.exe^> ^<voice .onnx^> ^<out folder^>
exit /b 2
