cmake_minimum_required(VERSION 3.13.1)

# 1. パスの設定
set(ei_sdk_dir "edge-impulse-sdk")
set(esp_nn_dir "${CMAKE_CURRENT_LIST_DIR}/${ei_sdk_dir}/porting/espressif/ESP-NN")
set(esp_dsp_dir "${CMAKE_CURRENT_LIST_DIR}/${ei_sdk_dir}/porting/espressif/esp-dsp")

# 2. ソースファイルの収集
file(GLOB_RECURSE SOURCE_FILES 
    "${ei_sdk_dir}/*.cpp" 
    "${ei_sdk_dir}/*.cc" 
    "${ei_sdk_dir}/*.c"
    "${ei_sdk_dir}/*.S"
    "model-parameters/*.cpp"
    "tflite-model/*.cpp"
)

# 3. インクルードディレクトリのリスト作成
# 存在する可能性が高い基本パスのみをまずリスト化
set(include_dirs
    "."
    "${ei_sdk_dir}"
    "${ei_sdk_dir}/classifier"
    "${ei_sdk_dir}/porting"
    "${ei_sdk_dir}/tensorflow"
    "${ei_sdk_dir}/third_party"
    "${ei_sdk_dir}/third_party/flatbuffers/include"
    "${esp_nn_dir}/include"
    "model-parameters"
    "tflite-model"
)

# 4. esp-dsp 関連のパスを「存在する場合のみ」追加する（エラー回避策）
set(dsp_candidate_paths
    "${esp_dsp_dir}/modules/common/include"
    "${esp_dsp_dir}/modules/common/misc"
    "${esp_dsp_dir}/modules/fft/include"
    "${esp_dsp_dir}/modules/fft/fixed/include" # 先ほどエラーになったパス
    "${esp_dsp_dir}/modules/fft/float/include"
    "${esp_dsp_dir}/modules/dotprod/include"
    "${esp_dsp_dir}/modules/matrix/include"
)

foreach(path ${dsp_candidate_paths})
    if(EXISTS "${path}")
        list(APPEND include_dirs "${path}")
    endif()
endforeach()

# 5. コンポーネントの登録
idf_component_register(
    SRCS ${SOURCE_FILES}
    INCLUDE_DIRS ${include_dirs}
    REQUIRES driver esp_timer log
)

# 6. コンパイル設定
target_compile_definitions(${COMPONENT_LIB} PUBLIC 
    EI_CLASSIFIER_TFLITE_ENABLE_ESP_NN=1
    EIDSP_USE_ESP_DSP=1
    TF_LITE_STATIC_MEMORY
    EI_MAX_SCRATCH_BUFFER_COUNT=32
)

if(IDF_TARGET STREQUAL "esp32s3")
    target_compile_definitions(${COMPONENT_LIB} PUBLIC 
        EI_CLASSIFIER_TFLITE_ENABLE_ESP_NN_S3=1
        ESP_NN_S3
    )

    foreach(src ${SOURCE_FILES})
        if(src MATCHES "\\.S$")
            set_source_files_properties(${src} PROPERTIES LANGUAGE ASM)
        endif()
    endforeach()

    target_compile_options(${COMPONENT_LIB} PRIVATE $<$<COMPILE_LANGUAGE:ASM>:-xassembler-with-cpp>)
endif()

# C++専用フラグ
target_compile_options(${COMPONENT_LIB} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17>)