# 고블린 동굴 움집 (GoblinHut)

동굴 안 고블린 거주지 프롭입니다. 신석기 움집(흙둔덕 + 원뿔 골조 + 초가)과 몽골 게르(천·가죽 + 밧줄 띠)를 섞은 형태이며,
손재주 나쁜 고블린이 낡은 삼베·가죽 조각을 엉성하게 기워 덮은 누더기 천막입니다. 입구는 좁고 낮은 터널형 현관이며,
가죽 거적이 입구의 절반 이상을 가리고 있습니다. 내부는 빛이 거의 들지 않아 검게 보입니다.

![입구](Source/Previews/UE_GoblinHut_Intact_Door.png)
![정면](Source/Previews/GoblinHut_Intact_Front.png)

## 폴더 구성

이 폴더 하나에 언리얼 에셋과 원본 파일이 모두 들어 있습니다.

```text
GoblinHut/
├── SM_GoblinHut_Intact      정상 형태 (Nanite, 볼록 충돌체 1개, 재질 슬롯 11개)
├── SM_GoblinHut_Ruined      한쪽 골조가 부러져 지붕이 주저앉은 형태
├── M_GoblinHut              마스터 머티리얼: UV 실사 텍스처 × Tint × 정점색(AO·그을음·얼룩)
├── MI_GoblinHut_<재질>      BarkA / BarkB / Rope / Hessian / Linen / Leather / LeatherDark / Thatch / Mud / Stone / Soot
├── Textures/                T_GoblinHut_<재질>_BC / _N / _ARM (2K, ARM = R:AO, G:Roughness, B:Metallic)
├── README.md                이 문서
└── Source/                  원본 (언리얼 에디터에는 보이지 않음)
    ├── GoblinHut_Intact.blend, GoblinHut_Ruined.blend   파트별로 편집 가능한 원본 (Blender 4.0)
    ├── SM_GoblinHut_*.fbx        언리얼에 임포트한 FBX (UCX 충돌체, 재질 슬롯, 정점색 포함)
    ├── PolyHaven/LICENSE.txt     원본 텍스처 출처·라이선스 기록 (JPG는 용량 때문에 git에 넣지 않음, 아래 '다시 만들기' 참고)
    ├── build_goblin_hut.py       모델 전체를 절차적으로 생성 (실측 UV, 재질 슬롯, 정점색)
    ├── bake_for_unreal.py        메시 합치기 + AO를 정점색에 굽기 + FBX 내보내기
    ├── import_to_unreal.py       언리얼 임포트 (텍스처·머티리얼·인스턴스·Nanite까지 자동)
    ├── verify_baked.py           내보낸 FBX를 실제 재질로 Blender에서 다시 렌더해 확인
    └── Previews/                 미리보기 이미지
```

## 재질

- 나무 기둥과 밧줄은 **GoblinCage(감옥)와 같은 나무껍질 텍스처**를 같은 색조로 씁니다. 두 프롭을 나란히 놓아도 같은 손으로 만든 것처럼 보이게 하려는 것입니다.
  - `MI_GoblinHut_BarkA/BarkB/Rope`는 `/Game/WH/Maps/Dungeon/Props/GoblinCage/Textures/T_GoblinCage_Bark*`를 **참조**합니다. GoblinCage 폴더를 지우거나 옮기면 이 나무 재질이 깨집니다.
- 천(삼베·리넨), 가죽, 초가, 흙, 돌은 Poly Haven 실사 텍스처입니다. 실제 크기에 맞춰 반복되도록 UV를 잡았습니다.
- 틈새 그늘(AO), 연기 구멍 쪽 그을음, 바닥 쪽 흙때, 얼룩은 정점색에 구워져 있습니다. `M_GoblinHut`의 `Vertex Color Strength`로 세기를 조절할 수 있습니다.
- 색감은 각 `MI_`의 `Tint`로 조절합니다.

**텍스처 라이선스**: 모두 Poly Haven CC0입니다. 출처 표기 의무가 없고, 상업적으로 사용할 수 있으며, 수익을 배분할 필요가 없고, 수정할 수 있습니다. 자세한 목록은 `Source/PolyHaven/LICENSE.txt`에 있습니다.

## 사용법

콘텐츠 브라우저의 `/Game/WH/Maps/Dungeon/Props/GoblinHut`에서 `SM_GoblinHut_Intact`(또는 `_Ruined`)를 레벨에 끌어다 놓으면 됩니다.

- 크기 약 488 × 475 × 264 cm, 피벗은 바닥 중앙입니다.
- 입구는 메시 로컬 **+Y** 방향입니다.
- 입구 개구부는 폭 약 70 cm, 높이 약 90 cm입니다. 고블린이 드나들 정도의 크기입니다.
- 입구는 가죽 거적(`Door_Flap_Hide`)이 왼쪽 절반 이상을 가리고 있고, 안쪽은 그을음 재질이라 어둡게 보입니다.
- 충돌체는 집 전체를 감싸는 볼록 껍데기 하나라서 **안으로 들어갈 수 없습니다**. 실내는 비어 있습니다.

## 다시 만들기 (수정이 필요할 때)

`Source/` 폴더를 `Content` 밖의 작업 폴더(예: `Saved/GoblinHut/`)로 복사한 뒤, 그 안에서 순서대로 실행합니다.
FBX가 `Unreal/` 하위 폴더에 생기는데, 이 파일이 `Content` 안에 생기지 않게 하려는 것입니다.

먼저 원본 텍스처 JPG를 받아 작업 폴더의 `PolyHaven/<세트이름>/` 아래에 둡니다. 링크는 `PolyHaven/LICENSE.txt`에 있습니다.
- 받는 해상도: 2K JPG
- 파일 이름: `<세트이름>_<맵>_2k.jpg`
- 천·가죽·초가·흙·돌 7종: `diff`, `nor_dx`, `arm` (brown_leather는 `albedo`로 받아지므로 `diff`로 이름을 바꿉니다)
- 나무껍질 2종(bark_brown_02, bark_willow_02): `diff`, `nor_dx`, `rough`, `ao` (`C:\UnrealProject\CH7\Asset\GoblinCage\Textures`에도 있습니다)

```
blender --background --factory-startup --python build_goblin_hut.py
blender --background GoblinHut_Intact.blend --python bake_for_unreal.py -- Intact
blender --background GoblinHut_Ruined.blend --python bake_for_unreal.py -- Ruined
UnrealEditor-Cmd.exe <ProjectWH.uproject> -run=pythonscript -script="<작업 폴더>/import_to_unreal.py" -unattended -nosplash
```

`import_to_unreal.py`는 기존 에셋을 그 자리에서 덮어씁니다. 레벨에 이미 배치한 액터도 참조가 유지됩니다. 실행 전에 에디터는 꺼 주세요.
색조만 바꿀 때는 이 과정 없이 에디터에서 `MI_GoblinHut_*`의 `Tint`만 고치면 됩니다.
수정한 `.blend`와 스크립트는 다시 이 `Source/` 폴더에 복사해 두면 됩니다.
