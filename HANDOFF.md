# 인수인계 (2026-12-28)

Lenovo TB710FU(Snapdragon 8 Gen 3, RAM 8 GB, 256 GB, 잠긴 부트로더)에서 macOS 27.3이 슬롯 b로 네이티브 부팅한다. 슬롯 a는 안드로이드(KernelSU 루트)다.

## 지금 상태

| 이미지 (`tb710fu-macos-private/`) | 내용 | 상태 |
|---|---|---|
| `slot-b-6g-gpu-auto` | RAM 6 GiB, GPU, 메뉴 기본값 macOS | 실기 확인. **문제가 생기면 이걸로 되돌린다** |
| `slot-b-6g-tp` | 위 + 트랙패드 누른 채 끌기 | 실기 확인 |
| `slot-b-6g-x4` (커널 2b3909e) | 위 + 원격 로그인 유지, macOS 밝기 조절, X4 코어 우선 | 부팅·밝기·원격 로그인 유지·Wi-Fi 실기 확인. X4 사용 약 2배(할 일 2) |
| `slot-b-6g-hw` (커널은 x4와 같음) | 위 + 소리·센서·동영상 파일, Bluetooth | **지금 설치됨.** Bluetooth 켜짐, 조도·가속도·방향 센서, 자동 밝기, 스피커 재생(앰프 4개 출력) 실기 확인 |

### 브랜치 `locked-bl-pl367` (2026-12-27, 실기 미확인)

원본 `dev`(fec02b4, pl367)를 합쳤다: X4 3.3 GHz, UFS 읽기 경로, 스케줄러·유휴 전력, GPU 클럭. 커널(run 52190609844)과 GPU addon(run 52112249283)은 CI를 통과했고, 태블릿에서는 아직 부팅하지 않았다. 할 일 2·3은 이 브랜치에서 이어 간다.

- 원본과 다르게 둔 것: 0019(슬롯 b를 0x7F로 표시)는 뺐다. 두 손가락 끌기, 밝기 하한, 오디오 마운트 로그는 우리 것을 유지했다. 우리 0023의 X4 마스크는 원본 0039·0048·0050으로 바꿨다. `uefi-lzma.yml`과 `tools/ci_firmware.py`는 지웠다(원본이 unixnu-tb710uefi로 옮김. `locked-bl` 기록에 있음).
- 첫 이미지는 지금의 6 GiB 메모리 창으로 만든다. 7.14 GiB는 그다음에 따로 시험한다(ADT의 `owned_memory_outside_reserved`, 커널 0044, 펌웨어 unixnu-tb710uefi@d4a545c의 메모리 표).
- Y700 Gen 4 포트(chenyuhao0628/legion-y700-gen4-macos, BSD-2-Clause-Patent)에서 가져온 것: USB 호스트 중 잠자기 막기(함정 64), PD 충전기를 USB 기기로 보지 않기(69), ADT `no-effaceable-storage=1`(79. 설치용 ADT에는 따로 넣어야 함), 화면 키보드의 가상 하드웨어 입력(아래).
- 성능 후보(아직 안 넣음, 기대가 큰 순서, 2026-12-28 조사):
  1. **CPU store-bypass 켜기(SSBS)**: XNU는 칩 헤더에 `HAS_ARM_FEAT_SSBS2`가 있을 때만 이 비트를 켜는데 우리가 쓰는 `BCM2837.h`에는 없다. 그래서 앞선 쓰기의 주소가 정해지기 전에는 읽기가 기다린다. zenbook-a14 포트(다른 CPU, Oryon)는 같은 원인으로 쓰고 곧 읽는 코드가 Windows의 0.18~0.56배였고, 켠 뒤 행렬 시험이 6.6 → 34.7이 됐다. 같은 코어(X4/A720/A520)의 uke 포트와 같은 칩의 caihong도 켰다. 상류 패치 `arm64-user-ssbs-default.patch`(앱만, `user-ssbs=0`으로 끔). 우리 기기의 이득은 미측정. 대가: 프로세스 안에서 Spectre v4가 가능해진다(애플 M1 이후·리눅스 기본과 같음).
  2. **범위 TLB 무효화(`__ARM_RANGE_TLBI__`)**: 애플 칩 헤더에는 있고 우리 헤더에는 없다. 지금은 페이지마다 명령 하나씩이고 `pmap_clear_refmod_range_options`도 꺼져 있다. 커널 바이너리에서 범위 명령 0개를 확인했다. UNIXNU_elden이 `ID_AA64ISAR0_EL1`로 확인하고 켜는 코드를 갖고 있다. 이득은 미측정(메모리 해제·프로세스 종료·메모리 압박 때).
  3. NativeMetal을 우리 고정판(7b8620c)에서 최신으로: `80333c59`(A750 명령 기록·해저드 조회), `86fd9f76`(텍스처 바인딩 경로), 영구 셰이더 캐시 `100be55d`. 같은 칩 태블릿에서 `86fd9f76`만으로 CP2077 +0.55~0.79 FPS. Adreno740 고정판(0bd6c5e4)과 커널 화면 코드도 같이 올려야 할 수 있다.
  4. UFS 완료 처리 전용 스레드(우선순위 93, Y700): 4K 임의 읽기 Q16 +36 %(UFS 4.1 기기 수치).
  5. UFS WriteBooster(Y700): 순차 쓰기 2.1~2.35 GB/s(UFS 4.1 기기 수치). 실행 중에만 켜는 플래그지만 저장소 쓰기라 백업 뒤에.
  6. RAM 5.9 → 7.14 GiB(원본 0044 + UEFI 48행 메모리 표). 커널 쪽은 들어 있고 UEFI 쪽이 남았다.
  7. GPU 페이지 표 일관 읽기(`WalkCoherent`)와 GPU 쪽 범위 TLB(caihong v531), GPU 메모리 속성 `0xFFF4`(지금 `0xFF44`; GPU 버퍼 대부분은 이미 일관성 매핑이라 영향이 작을 수 있다). 따로 잰 수치는 없다.
  8. DEVELOPMENT 커널의 추적 코드 더 빼기(상류 `4e9ef649`): iotracking, lock_stats, iotrace, microstackshot, importance_trace. UBSan과 사용자/커널 시간 재기는 이미 뺐다(0047, 0051).
  9. CPU 유휴 예측(TEO)과 클러스터 깊은 잠(caihong `PadCpuIdle.cpp`): 성능보다 배터리.
  - 새 이미지에 넣은 것: `vm-swapin-io=1`. 스왑에서 읽어 올 때 I/O 우선순위를 올리는 코드가 우리 커널에 있지만 `native-apfs-root`만 보고 켜져서 `native-ufs-root`인 우리는 꺼져 있었다(상류 `ffab0a39`가 고친 것과 같은 문제).
  - 이미 있는 것(다시 하지 말 것): 시계 읽기 함정 제거(`timebase-user=1`), 스케줄러 검사 끄기, `validation_disables` 기본값(0051), pmap 128개 묶음 해제, 암호 명령, PIPT 캐시 빠른 길.
  - macOS 서비스 끄기(Spotlight, mediaanalysisd 등)는 측정된 이득을 찾지 못해 넣지 않는다.
  - 하지 않는 것: GPU 903 MHz 초과(이 칩 등급의 순정 표 최대값이고, 원본이 950 MHz 이상에서 클럭 붕괴를 봤다), GPU IFPC(Y700 함정 72, 멈춤).
  - UFS MCQ(큐 4개): 같은 칩의 caihong에는 들어 있고(`PadUfsMcq.inc`), Y700(다른 칩)은 조사 뒤 보류했다. 우리 어댑터(0013–0021)와 구조가 달라 옮기는 일이 크다. 2번 다음에 본다.
- **충전 제한** (`Tb710fuBattmgr`, 실기 미확인): 부팅 인자 `tb710fu-charge-limit=80` 또는 `sudo sysctl kern.tb710fu_charge_limit=80`(재시동하면 사라짐). 0 또는 50–99. 한도에서 충전 전류를 0으로 두고, 5 % 아래로 내려가거나 충전기를 빼거나 끄면 펌웨어의 최대값(속성 11)으로 되돌린다. 기본은 끔.
- **USB-C 화면 출력** (`Tb710fuDp.cpp`, `GopExternalDisplay.cpp`, 실기 미확인): 부팅 인자 `tb710fu-dp`, 기본 0(끔), 1은 링크 연결과 색 막대, 2는 두 번째 바탕화면. 이전의 복제 코드(`Tb710fuDpPhy.h`, `Tb710fuDpScanout.h`)는 화면이 나올 수 없는 상태라 지웠다. UniXNU-caihong의 PadDp를 옮기고 레노버 SM8650 커널과 대조했다. 8비트 SDR, 최대 3840×2160이고 소리는 없다. 시험 순서: `1`로 색 막대 확인 → `2`. 상태는 `sysctl kern.tb710fu_dp_status`로 본다. 모니터 표면은 화면 SMMU 슬롯 8–11을 쓴다(`patches/ufs/0017`: 8 → 12칸).
- **12-27에 만든 `slot-b-6g-pl367`·`-dp`는 쓰면 안 된다**(이름을 `DO-NOT-FLASH-…`로 바꿈). 새 커널은 16 KiB 페이지라 물리·가상 주소가 32 MiB 단위로 맞아야 하는데, 지금 쓰는 UEFI의 DarwinBoot(5243c68)는 2 MiB 단위로만 맞춘다. 부팅하면 커널로 넘어간 직후 멈춘다. `VERIFY PASS`는 서명만 보므로 이것을 못 잡았다. 이제 `build_image.sh`가 `check_align.py`로 거부한다.
- 짝이 맞는 UEFI: 브랜치 `locked-bl-uefi32`(우리 펌웨어 그대로, DarwinBoot만 65b337aa)의 `uefi-lzma.yml` → `tools/locked/make_carrier.sh FIRMWARE_DIR uefi32` → `CARRIER=$PRIV/tools/carrier-uefi32/boot-carrier.img build_image.sh …`. 옛 4 KiB 커널도 이 UEFI로 부팅할 수 있는 정렬이다.
- 부팅 인자를 원본 pl367에 맞췄다: `serial=3 debug=0x14e diag=1 vm_compression_limit=…`를 빼고 `kc-segment-release=1`(약 40 MiB 회수), `kern.maxvnodes=98304`. `log=1`은 우리 디스크 로그라서 남긴다.
- **다음에 쓸 이미지** `slot-b-6g-pl367b`(2026-12-28): 위 커널 + 새 UEFI, 충전 제한 80 %, `vm-swapin-io=1`. `slot-b-6g-pl367b-dp`는 여기에 외부 화면(`tb710fu-dp=2`)만 더한 것. 둘 다 `ALIGN CHECK`·`FAT CHECK`·`VERIFY PASS`, `boot_b`가 새 UEFI와 같은 것까지 확인했다. **실기 부팅은 아직 안 했다.** 커널로 넘어가기 직전 오른쪽 아래 초록 사각형이 보여야 한다. 안 되면 `slot-b-6g-hw`로 돌아간다.
- `slot-b-6g-dim`: 밝기가 끝없이 내려가던 문제를 고친 이미지. `VERIFY PASS`, 아직 쓰지 않음. 먼저 개인 백업을 한다.

지금 슬롯 b는 1회용으로 부팅했으므로, **macOS를 재시동하면 안드로이드로 간다.** 돌아오려면 안드로이드에서 KernelSU 앱 → 모듈 "Reboot to macOS"(v2)를 누른다.

### 원본(limingerf/UniXNU-tb710fu)이 된다고 한 것과 비교

| 기능 | 우리 태블릿 | 비고 |
|---|---|---|
| 부팅, 내장 저장소, Wi-Fi, 배터리, 포고 키보드·트랙패드, 터치, 144 Hz, GPU 가속, 커버 잠자기, CPU·GPU 클럭 조절 | 됨 | |
| macOS 밝기 조절 | 됨 | 원본 설정만으로는 슬라이더가 없었다. `vmm-hide`에 corebrightnessd를 넣어 해결 |
| 전·후면 카메라 | macOS에 장치로 보임 | 화면이 나오는지는 미확인 |
| 하드웨어 동영상(Iris33), USB 3.0 OTG, 펜, PlayCover | 미확인 | 동영상 펌웨어 `vpu33_4v.mbn`도 빠져 있어 넣었다(드라이버가 읽음, 재생 미확인) |
| App Store | 미확인 | 스토어 설정은 받아 온다. Apple 계정 인증 때 기기 인증서(BAA) 단계는 매번 실패하지만 macOS는 무시하고 진행한다. 로그인 결과는 사용자가 확인해야 한다 |
| 소리 | 스피커 재생됨 | 앰프 설정 `aw88461_tb710fu.bin`과 플러그인이 addon에 빠져 있었다. 플러그인은 한 번 수동 복사(할 일 1). 마이크는 장치로 보이나 녹음 미확인 |
| 자동 밝기, 방향 센서 | 됨 | `sensors.pack`과 부팅 인자 `tb710fu-als=1`이 빠져 있었다. **화면 자동 회전은 안 됨**: OPDTouchControl 앱(`tools/tb710fu-touch-suite`)이 필요 |
| Bluetooth | 켜짐 | `bluetoothd`가 `kern.hv_vmm_present`를 보고 `APPLE_VIRTUAL`로 떨어졌다. `vmm-hide`에 `bluetoothd`를 넣어 해결. 기기 연결은 미확인 |
| 설정의 에너지 모드 연동 | 설치 안 함 | `tablet-services.yml` 산출물의 `sudo ./install-services.sh`. 없으면 커널은 항상 자동(Balanced)이다 |
| 메뉴 막대·잠금 화면 터치 도구 | 설치 안 함 | `tools/tb710fu-touch-suite` |
| 부팅 메뉴의 0x7F | 일부러 안 씀 | 우리는 1회 시도 뒤 안드로이드 복귀 |

우리 바탕은 원본 `main`(4c507c1, 2026-12-22)의 전부다. 원본 `dev`에는 새 커밋이 62개 있다(2026-12-25 기준).

## 준비

### A. 태블릿의 macOS에서 바로 작업할 때 (지금 사용자의 방식)

1. Xcode 명령행 도구가 없어 `git`, `python3`, `cc`가 없다. 사용자가 터미널에서 `xcode-select --install`을 실행하고 창에서 설치를 누른다. Homebrew는 있다(`/opt/homebrew`).
2. 그다음 B의 명령을 그대로 쓴다.
3. **이 macOS에서는 자기 이미지(슬롯 b)를 쓸 수 없다.** `diskutil list`에 unixnu의 데이터 영역만 보이고 부팅 파티션은 보이지 않는다. 소스 수정, CI 실행, 이미지 만들기까지는 되고, 쓰기는 태블릿을 안드로이드로 부팅해 adb가 되는 다른 컴퓨터에서 한다.
4. macOS를 재시동하면 Claude 세션도 끊기고 안드로이드로 넘어간다. 재시동 전에 할 일을 커밋한다.

### B. 처음 한 번

```sh
mkdir -p ~/tb710fu && cd ~/tb710fu
git clone -b locked-bl https://github.com/bmk-keyeast/UniXNU-tb710fu-macos.git
bash UniXNU-tb710fu-macos/tools/locked/setup_mac.sh     # Homebrew 필요. 마지막에 빠진 것을 알려 준다
gh auth login                                           # CI 산출물을 받을 때. 로그인은 사용자가 한다
```

`setup_mac.sh`는 옆 폴더에 서명 도구(UniXNU-tb710fu), 프레임워크(UniXNU 0c1bac3), venv, avbverify를 만든다. 워크플로 `locked-tools-mac.yml`이 깨끗한 Apple 실리콘 러너에서 이 준비 과정을 시험한다.
이후 스크립트는 bash 4 이상으로 실행한다: `$(brew --prefix)/bin/bash tools/locked/…`

**비공개 폴더는 GitHub에 없다.** 태블릿 macOS에는 2026-12-25에 `~/tb710fu/tb710fu-macos-private/`로 이미 복사해 두었다(SHA-256 대조함). 다른 컴퓨터에서는 윈도우 PC의 `tb710fu-macos-private/handoff-mac.tar`(약 1.2 GB)를 직접 옮겨 `~/tb710fu/`에서 푼다(`tar -xf`). 없으면 이미지를 만들거나 쓸 수 없지만, 소스 수정과 CI 빌드는 할 수 있다.

## 커널을 고쳐서 태블릿에 올리기

1. 소스를 고치고 `locked-bl`에 푸시한다(`[skip ci]`).
2. 빌드: `gh workflow run macos-kernel.yml --ref locked-bl -f stage=prelink -f runner=macos-26-intel` (약 30분). arm64 `macos-26`은 러너를 못 잡고 취소되는 일이 많다. 산출물은 **3일** 뒤 사라진다.
3. 이미지: `tools/locked/build_image.sh RUN:<run id> TAG` → `$PRIV/slot-b-TAG`. 마지막에 `VERIFY PASS`가 없으면 쓰지 않는다.
4. 태블릿을 안드로이드로 부팅하고 USB로 연결한 뒤: `tools/locked/flash_slot_b.sh $PRIV/slot-b-TAG/slot-b`. 슬롯 b를 쓰고, 대조하고, 시도 횟수를 1로 맞추고, macOS로 재부팅한다.
5. 부팅에 실패하거나 macOS를 재시동하면 안드로이드로 돌아온다. 그때 `tools/locked/read_klog.sh $PRIV/klog-N`으로 직전 macOS 커널 로그를 받는다(재시동·비정상 종료 때 저장됨. 패닉은 저장되지 않는다).

`build_image.sh`가 하는 일: 커널에 진입 색 띠(`probe_fileset.py`)와 로그 저장 + 추가 인자(`probe_klog.py`)를 넣고, 봉인하고, LZMA로 눌러 기존 payload의 커널만 바꾸고(`fat_replace.py`), 슬롯 b 세 파일을 서명해 실제 libavb로 검증한다. 2026-12-25에 `slot-b-6g-tp`를 다시 만들어 서명용 무작위 salt를 빼고 똑같이 나오는 것을 확인했다.

- 부팅 인자는 payload의 `/EFI/UniXNU/unixnu.toml`에 있고 **1023바이트가 한도**다(지금 1020). 넘치는 것은 `EXTRA_ARGS`로 커널 안에 넣는다.
- 안드로이드에서 macOS로 가기: KernelSU 앱 → 모듈 "Reboot to macOS" → 실행 버튼. 소스는 `tools/locked/ksu-switch-to-macos/`(세 파일을 zip으로 묶어 설치). v2부터 시도 횟수를 1로 맞춘다.

## 태블릿에 접속하기

- macOS: 시스템 설정 → 일반 → 공유 → 원격 로그인. x4 이미지부터는 재부팅해도 켜져 있다. 맥에서 새 키를 만들어(`ssh-keygen`) 사용자가 태블릿 `~/.ssh/authorized_keys`에 넣는다. 로그는 zsh 내장 `log`가 아니라 `/usr/bin/log`를 쓴다.
- SSH로 화면을 보거나(`screencapture -x`) 누르려면 태블릿에서 `sshd-keygen-wrapper`에 "화면 및 시스템 오디오 녹음"과 "기기 제어 및 데이터 접근"(예전의 손쉬운 사용)을 허용해야 한다. 지금은 허용돼 있다.
- 태블릿을 누르는 시험 전에는 사용자가 쓰고 있지 않은지 확인한다(`HIDIdleTime`). 커버를 닫으면 잠들어 SSH가 끊긴다.
- macOS 재시동(sudo 없이): `osascript -e 'tell application "System Events" to restart'`

## 화면 키보드

`tools/macos/tb710fu-osk.js`(JXA, 컴파일 불필요)를 `/Users/Shared/TB710FU/`에, `tb710fu-osk.plist`를 `~/Library/LaunchAgents/`에 둔다. 고친 뒤 `launchctl kickstart -k gui/$(id -u)/local.tb710fu.osk`. 회귀 시험은 `test-osk.js`.
키는 터치 드라이버의 가상 하드웨어 키보드로 보낸다(HID 0x27c6:0x9969, feature report 7, 규격은 `package/Tb710fuInput/Opd2515KbdProto.h`). 장치가 없거나 오류가 나면 예전 방식(CGEvent)으로 돌아가고, 어느 쪽인지 `/tmp/tb710fu-osk.log`에 찍는다. 입력칸을 누를 때 저절로 뜨는 것은 여전히 "기기 제어 및 데이터 접근" 권한이 필요하다. **2026-12-27 변경, 실기 미확인.** 태블릿에는 아직 예전 파일이 있다.
JXA 함정: NSInteger는 문자열로 온다(`Number()` 필요). 구조체를 받는 메서드는 재정의할 수 없다. CGColor를 넘기면 죽는다.

## 할 일 (중요한 순서)

1. **소리 플러그인 자동 연결.** 커널 0022가 `/private/var/ngpu/audio`를 `/Library/Audio/Plug-Ins/HAL`에 마운트해야 하는데 우리 기기에서는 마운트되지 않는다(파일은 `/private/var/ngpu/audio`에 도착함). 결과(`native_gpu_addon4_stage/status`)를 커널이 찍지 않아 원인 미확인. 지금은 사용자가 한 번 복사해서 쓴다: `sudo cp -R /private/var/ngpu/audio/Tb710fuAudio.driver /Library/Audio/Plug-Ins/HAL/ && sudo killall coreaudiod`. Data를 초기화하거나 플러그인을 새로 빌드하면 다시 복사해야 한다(새 cdhash는 trust cache에도 필요).
2. **X4 코어 마저 올리기.** 우리 수정(0023의 migration mask)으로 바쁜 스레드 하나의 X4 표본이 약 14 % → 28~34 %가 됐다(부하 1.2일 때 `tools/macos/bench-cores.js 10 33` 두 번). 대신 코어 이동이 10초에 56회 → 약 180회로 늘었다. 아직 대부분은 A720에서 돈다. 원본 `dev`의 `patches/xnu/platform/0039-tb710fu-edge-prime-rebalance.patch`(원본 측정 0 → 24 %)와 비교해 나은 쪽을 고른다. 부하가 높을 때 재면 값이 의미 없다.
3. **원본 `dev` 합치기.** 저장소 읽기 898 → 1390–1519 MB/s, 메모리 40 MiB 회수, GPU 클럭 안정화 등이 있다. 원본도 일부는 "공식 확인 전"이라고 적었다. 패치 폴더 구조가 바뀌었으므로(`core`/`platform`) 별도 브랜치에서 합치고, 한 번에 하나씩 실기에서 확인한다. 미리 합쳐 보면 충돌은 세 파일뿐이다(`uefi-lzma.yml`, `tools/ci_firmware.py`, `scripts/build-tb710fu-native-metal-v2.py`).
4. **잠자기 뒤 시계가 늦어진다.** 커버를 닫았다 열자 165초 느렸고 바로 맞춰지지 않았다. 잠든 동안 시간이 흐르지 않는 것으로 보인다(`IOPMrootDomain`, RTC, `timed` 쪽 확인).
5. **사진 앱을 열면 커널 패닉**(1회, 화면 글자와 로그 없이 재부팅). 다른 원인 불명 재부팅도 1회. 패닉 문구를 화면에 그리는 `probe_bands.py --panic-text`는 `probe_klog.py`와 같은 빈 공간(ENTRY+0x200..0xB70)을 써서 함께 못 넣는다. 자리를 옮기거나 패닉 때 로그를 저장하게 해야 한다.
6. **로그인 화면에서 audiomxd가 쉬지 않고 재접속**해 CPU를 쓴다. 로그인하면 멈춘다.
7. **GPU 진단 패치 0054 빌드**(`macos-gpu-addon.yml`): Intel 러너가 끊겨 실패했다(코드 오류 아님). 다시 돌리면 된다.
8. USB-C 화면 출력과 충전 제한을 실기에서 시험한다(위 `locked-bl-pl367` 절). 모니터와 DP 지원 USB-C 케이블이 필요하다.
9. 저장 공간 확장: `unixnu`(100 GiB)는 userdata(114.7 GiB) 바로 뒤에 있다. userdata 끝을 잘라 두 번째 파티션으로 만들고 드라이버가 추가 디스크로 보여 주는 방법이면 macOS를 유지할 수 있다(미착수).
10. 화면 자동 회전(OPDTouchControl), 마이크 녹음, 동영상 디코드, Bluetooth 기기 연결 확인.

해 봤는데 안 된 것: RAM 6.3 GiB(부팅 멈춤), 백그라운드 분석 서비스 끄기(SIP가 막음).
