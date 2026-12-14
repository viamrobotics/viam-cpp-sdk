# Copyright 2023 Viam Inc.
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

add_executable(multi_module
  main.cpp
)

target_link_libraries(multi_module
  PRIVATE Threads::Threads
  viam-cpp-sdk::viamsdk
)

install(
  TARGETS multi_module
  COMPONENT examples
)

add_executable(multi_module_client)
target_sources(multi_module_client
  PRIVATE
    client.cpp
)

target_link_libraries(multi_module_client
  viam-cpp-sdk::viamsdk
)

install(
  TARGETS multi_module_client
  COMPONENT examples
)
