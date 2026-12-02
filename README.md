# TOY BASEBALL

Visual Studio에서 OpenGL 3.3으로 야구장 모델을 띄우는 프로젝트입니다.

1. **C++를 사용한 데스크톱 개발** 워크로드와 Windows SDK가 설치된 Visual Studio에서 `TOY_BASEBALL.sln`을 엽니다.
2. **Debug / x64**를 선택하고 **Ctrl+F5**로 실행합니다.
3. 로비에서 **PLAY BALL**을 누르고 팀을 선택해 경기를 시작합니다. **Esc**로 메뉴를 열면 경기가 일시정지됩니다.

메뉴에서 **RESUME**은 계속하기, **MAIN MENU**는 진행 중인 경기를 초기화하고 로비로 돌아가기, **QUIT**은 종료입니다. 마우스로 클릭하거나 **↑/↓ 또는 W/S**로 선택하고 **Enter/Space**로 실행합니다. **Esc**를 다시 누르면 메뉴를 닫고 계속합니다. **Q**는 메뉴가 닫혀 있을 때 바로 종료합니다.

GLEW, GLFW, GLM의 x64 빌드에 필요한 파일은 `Dependencies`에 있습니다. 빌드하면 셰이더, DLL, 경기장 OBJ/MTL이 실행 파일이 있는 `bin/x64/Debug`에 복사됩니다. 의존성 설정은 `GraphicsCommon.props`에 있습니다.

기존 Project2의 흐름에 맞춰 `Game/TOY_BASEBALL.cpp`의 `main()`에서 창을 준비하고, `InitBuffer()`에서 모델을 올리고, `drawScene()`에서 카메라와 조명을 적용합니다. `Game/Model.cpp`가 `Assets/Models/stadium.obj`의 삼각형과 법선, MTL의 재질색과 발광색을 읽습니다.
