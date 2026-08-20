# SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: Apache-2.0
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# Reached only when the root build has found matching protoc and libprotobuf.
# Generated files remain private build artifacts of this Chakra-only target.
chakra_schema_dir = meson.current_source_dir() / 'third_party/chakra/schema'
chakra_generated_proto = custom_target(
    'chakra-generated-protobuf',
    input: [
        'third_party/chakra/schema/et_def.proto',
        'third_party/chakra/schema/storage.proto',
    ],
    output: [
        'et_def.pb.cc',
        'et_def.pb.h',
        'storage.pb.cc',
        'storage.pb.h',
    ],
    command: [
        chakra_protoc,
        '--proto_path=' + chakra_schema_dir,
        '--cpp_out=@OUTDIR@',
        chakra_schema_dir / 'et_def.proto',
        chakra_schema_dir / 'storage.proto',
    ],
)

chakra_serialization_inc = include_directories('.')
chakra_serialization_lib = static_library(
    'nixl_chakra_serialization',
    [
        chakra_generated_proto,
        'chakra_protobuf_stream.cpp',
        'chakra_record_mapper.cpp',
    ],
    include_directories: [chakra_serialization_inc, nixl_inc_dirs],
    dependencies: chakra_protobuf_dep,
    pic: true,
    install: false,
)

chakra_serialization_dep = declare_dependency(
    link_with: chakra_serialization_lib,
    include_directories: [chakra_serialization_inc, nixl_inc_dirs],
    dependencies: chakra_protobuf_dep,
)

chakra_backend_lib = shared_library(
    'libtrace_backend_chakra',
    [
        'chakra_plugin.cpp',
        'chakra_backend.cpp',
    ],
    include_directories: [chakra_serialization_inc, nixl_inc_dirs, utils_inc_dirs],
    dependencies: [
        chakra_serialization_dep,
        nixl_common_dep,
        absl_log_dep,
        thread_dep,
    ],
    install: true,
    install_dir: plugin_install_dir,
    name_prefix: '',
)

chakra_backend_dep = declare_dependency(
    link_with: chakra_backend_lib,
    include_directories: [chakra_serialization_inc, nixl_inc_dirs, utils_inc_dirs],
    dependencies: [chakra_serialization_dep, nixl_common_dep],
)

message('Building Chakra trace backend plugin')
