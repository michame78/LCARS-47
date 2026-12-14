import subprocess,sys
from pathlib import Path
root=Path(__file__).resolve().parent
build=Path.home()/'AppData/Local/hermes/cache/scratch/lcars-r2-build'
board='esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,USBMode=hwcdc,CDCOnBoot=cdc'
cmd=['C:/AI/Nastroje/arduino-cli/arduino-cli.exe','compile','--fqbn',board,'--jobs','4','--build-path',str(build)]
for lang in ('cpp','c'):cmd.extend(['--build-property','compiler.'+lang+'.extra_flags=-MMD -c -DLV_CONF_PATH=DeskBotLvglConfig.h'])
if '--clean' in sys.argv:cmd.append('--clean')
cmd.append(str(root/'WaveshareDeskBot'))
raise SystemExit(subprocess.call(cmd))
