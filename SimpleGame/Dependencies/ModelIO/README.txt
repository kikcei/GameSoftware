Model IO dependencies (vendored, MIT)

cgltf 1.15
https://github.com/jkuhlmann/cgltf/tree/v1.15
Header: https://raw.githubusercontent.com/jkuhlmann/cgltf/v1.15/cgltf.h
License: cgltf-LICENSE.txt
SHA256 cgltf.h: e378a21c084bf1f288bb799de827bb26906efb024255f1ecf1705ea13f11c6ec
Implementation is compiled only in ModelAsset.cpp.

nlohmann/json 3.12.0
https://github.com/nlohmann/json/tree/v3.12.0
Header: https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp
License: json-LICENSE.txt
SHA256 json.hpp: aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63
Used only in ModelRepository.cpp; no vendor types in the public model API.

Format reference:
https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html

No package manager, network download at build/runtime or extra runtime DLL is required.
Keep upstream headers and their license files intact. Do not apply project formatting here.
The game supports the explicit subset described in 모델_로더_사용_안내.txt.
