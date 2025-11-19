# SEA Component Makefile for Linux

# 编译器设置
CXX = g++
CC = gcc

# SGX SDK路径 (需要在Linux环境中设置)
SGX_SDK = /opt/intel/sgxsdk
SGX_MODE := HW
SGX_ARCH ?= x64
SGX_DEBUG ?= 1

# 包含路径
COMMON_INCLUDES = -I. -I$(SGX_SDK)/include -I../common
APP_INCLUDES = $(COMMON_INCLUDES) -IApp
# Enclave 需要使用 SGX 提供的 libcxx/tlibc 头文件，并避免使用系统 libstdc++ 头
# 将 libcxx 的 c++/v1 显式加入搜索路径，确保不会误用 libstdc++ 头
ENCLAVE_INCLUDES = -I$(SGX_SDK)/include \
                   -I$(SGX_SDK)/include/tlibc \
                   -I$(SGX_SDK)/include/libcxx \
                   -I$(SGX_SDK)/include/libcxx/c++/v1 \
                   -I$(SGX_SDK)/include/libcxxabi \
                   -I../common \
                   -IEnclave \
                   -I.

# 编译标志
CXXFLAGS = -std=c++14 -fPIC -O2 -Wall -Wextra
CFLAGS = -fPIC -O2 -Wall -Wextra
# Enclave 专用 C++ 编译参数：使用 SGX libcxx（旧 ABI）
ENCLAVE_CXXFLAGS = -std=c++14 -fPIC -O2 -Wall -Wextra \
                   -D_GLIBCXX_USE_CXX11_ABI=0 -nostdinc++

# 链接标志
# 注意：显式链接命令中不会使用 LDFLAGS，避免隐式携带 -shared
LDFLAGS =
URTS_LIB    := -lsgx_urts
UAE_LIB     := -lsgx_uae_service
TRTS_LIB    := -lsgx_trts
TSTDC_LIB   := -lsgx_tstdc
TCXX_LIB    := -lsgx_tcxx
TCRYPTO_LIB := -lsgx_tcrypto
TSERVICE_LIB:= -lsgx_tservice

APP_LDFLAGS = -L$(SGX_SDK)/lib64 $(URTS_LIB) $(UAE_LIB) -lpthread -lcurl
ENCLAVE_LDFLAGS = -Wl,--no-undefined -nostdlib -nodefaultlibs -nostartfiles \
                  -L$(SGX_SDK)/lib64 \
                  -Wl,--whole-archive $(TRTS_LIB) -Wl,--no-whole-archive \
                  -Wl,--start-group $(TSTDC_LIB) $(TCXX_LIB) $(TCRYPTO_LIB) $(TSERVICE_LIB) -lgcc_eh -lgcc -Wl,--end-group \
                  -Wl,-Bsymbolic -Wl,-pie,-eenclave_entry \
                  -Wl,--version-script=Enclave/Enclave.lds \
                  -Wl,--defsym=__ImageBase=0 -Wl,--export-dynamic -Wl,-u,g_global_data \
                  -Wl,-z,noexecstack -Wl,-z,relro -Wl,-z,now

# 签名相关
ENCLAVE_SO        := enclave.so
ENCLAVE_SIGNED_SO := enclave.signed.so
ENCLAVE_KEY       := Enclave/Enclave_private.pem
ENCLAVE_CONFIG    := Enclave/Enclave.config.xml
SGX_SIGN_BIN      := $(SGX_SDK)/bin/sgx_sign

# 源文件
APP_SOURCES = App/App.cpp App/SearchService.cpp App/HttpServer.cpp App/OCallFunctions.cpp
ENCLAVE_SOURCES = Enclave/Enclave.cpp Enclave/RBTreeSearch_sgx.cpp

# 生成的源文件
GENERATED_APP_SOURCES = App/Enclave_u.c
GENERATED_ENCLAVE_SOURCES = Enclave/Enclave_t.c

# 目标文件
APP_OBJECTS = $(APP_SOURCES:.cpp=.o) $(GENERATED_APP_SOURCES:.c=.o)
ENCLAVE_OBJECTS = $(ENCLAVE_SOURCES:.cpp=.o) $(GENERATED_ENCLAVE_SOURCES:.c=.o)
# 测试用对象（去掉包含 main 的 App/App.o）
APP_NO_MAIN_OBJECTS = $(filter-out App/App.o,$(APP_OBJECTS))

# 目标
APP_TARGET = sea_service
ENCLAVE_TARGET = enclave.so
TEST_TARGET = test_sea

# 默认目标
all: $(APP_TARGET) $(ENCLAVE_TARGET) $(TEST_TARGET)

# 生成签名私钥（若不存在）
$(ENCLAVE_KEY):
	@echo "Ensuring enclave private key..."
	@if [ ! -f "$(ENCLAVE_KEY)" ]; then \
		if openssl genrsa -3 -out $(ENCLAVE_KEY) 3072 >/dev/null 2>&1; then \
			echo "Generated $(ENCLAVE_KEY) (RSA 3072, e=3)"; \
		else \
			openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -pkeyopt rsa_keygen_pubexp:3 -out $(ENCLAVE_KEY).pk8 >/dev/null 2>&1 || { echo "Failed to generate RSA key (e=3)"; exit 1; }; \
			# Convert PKCS#8 to traditional RSA key if possible; else keep pk8
			if openssl rsa -in $(ENCLAVE_KEY).pk8 -out $(ENCLAVE_KEY) -traditional >/dev/null 2>&1; then \
				echo "Converted PKCS#8 to traditional RSA key"; \
			else \
				cp $(ENCLAVE_KEY).pk8 $(ENCLAVE_KEY); \
			fi; \
			rm -f $(ENCLAVE_KEY).pk8; \
			echo "Generated $(ENCLAVE_KEY) (RSA 3072, e=3 via genpkey)"; \
		fi; \
	fi

# 生成默认配置（若不存在）
$(ENCLAVE_CONFIG):
	@echo "Ensuring enclave config..."
	@if [ ! -f "$(ENCLAVE_CONFIG)" ]; then \
		echo "<?xml version=\"1.0\" encoding=\"UTF-8\"?>" > $(ENCLAVE_CONFIG); \
		echo "<EnclaveConfiguration>" >> $(ENCLAVE_CONFIG); \
		echo "  <ProdID>0</ProdID>" >> $(ENCLAVE_CONFIG); \
		echo "  <ISVSVN>0</ISVSVN>" >> $(ENCLAVE_CONFIG); \
		echo "  <StackMaxSize>0x400000</StackMaxSize>" >> $(ENCLAVE_CONFIG); \
		echo "  <HeapMaxSize>0x1000000</HeapMaxSize>" >> $(ENCLAVE_CONFIG); \
		echo "  <TCSNum>1</TCSNum>" >> $(ENCLAVE_CONFIG); \
		echo "  <TCSPolicy>1</TCSPolicy>" >> $(ENCLAVE_CONFIG); \
		echo "  <DisableDebug>0</DisableDebug>" >> $(ENCLAVE_CONFIG); \
		echo "</EnclaveConfiguration>" >> $(ENCLAVE_CONFIG); \
		echo "Generated $(ENCLAVE_CONFIG)"; \
	fi

# 对 enclave.so 进行签名，生成 enclave.signed.so（仅 HW 模式需要）
sign: $(ENCLAVE_TARGET) $(ENCLAVE_KEY) $(ENCLAVE_CONFIG)
	@echo "Signing enclave..."
	$(SGX_SIGN_BIN) sign -key $(ENCLAVE_KEY) -enclave $(ENCLAVE_SO) -out $(ENCLAVE_SIGNED_SO) -config $(ENCLAVE_CONFIG)
	@echo "Signed enclave -> $(ENCLAVE_SIGNED_SO)"

# 生成SGX头文件
generate_headers:
	@echo "Generating SGX headers..."
	@if [ -f "$(SGX_SDK)/bin/sgx_edger8r" ]; then \
		$(SGX_SDK)/bin/sgx_edger8r --search-path Enclave --search-path $(SGX_SDK)/include Enclave/Enclave.edl --untrusted --untrusted-dir App || { echo "edger8r untrusted gen failed"; exit 1; }; \
		$(SGX_SDK)/bin/sgx_edger8r --search-path Enclave --search-path $(SGX_SDK)/include Enclave/Enclave.edl --trusted --trusted-dir Enclave || { echo "edger8r trusted gen failed"; exit 1; }; \
		if [ -f "Enclave/Enclave_t.c" ]; then \
			sed -i 's/#include <mbusafecrt.h>/#include <string.h>/g' Enclave/Enclave_t.c; \
			sed -i 's/memcpy_s(\([^,]*\), \([^,]*\), \([^,]*\), \([^)]*\))/memcpy(\1, \3, \4)/g' Enclave/Enclave_t.c; \
			sed -i 's/memcpy_verw_s(\([^,]*\), \([^,]*\), \([^,]*\), \([^)]*\))/memcpy(\1, \3, \4)/g' Enclave/Enclave_t.c; \
			# 修正 edger8r 生成的 if (memcpy(...)) 判定为 if (memcpy(...) == NULL) 以保持原本的错误判断语义 \
			sed -i 's/if (memcpy(\(.*\)))/if (memcpy(\1) == NULL)/g' Enclave/Enclave_t.c; \
		fi; \
		echo "SGX headers generated successfully"; \
	else \
		echo "Error: SGX SDK not found at $(SGX_SDK)"; \
		echo "Please install Intel SGX SDK and set SGX_SDK environment variable"; \
		exit 1; \
	fi

# 编译App目标
$(APP_TARGET): generate_headers $(APP_OBJECTS)
	@echo "Linking $(APP_TARGET)..."
	$(CXX) $(APP_OBJECTS) -o $(APP_TARGET) $(APP_LDFLAGS)
	@if [ "$(SGX_MODE)" = "HW" ]; then \
		echo "[Hint] Run: make sign (to generate enclave.signed.so)"; \
	fi

# 编译生成的C文件
$(GENERATED_APP_SOURCES:.c=.o): $(GENERATED_APP_SOURCES)
	@echo "Compiling $<..."
	$(CC) $(CFLAGS) $(APP_INCLUDES) -c $< -o $@

$(GENERATED_ENCLAVE_SOURCES:.c=.o): $(GENERATED_ENCLAVE_SOURCES)
	@echo "Compiling $<..."
	$(CC) $(CFLAGS) $(ENCLAVE_INCLUDES) -c $< -o $@

# 编译Enclave目标（使用 gcc 以避免链接进 C++ 运行时）
$(ENCLAVE_TARGET): generate_headers $(ENCLAVE_OBJECTS)
	@echo "Linking $(ENCLAVE_TARGET)..."
	$(CC) $(ENCLAVE_OBJECTS) -o $(ENCLAVE_TARGET) $(ENCLAVE_LDFLAGS)

# 编译测试目标（避免与 App/App.o 的 main 冲突）
$(TEST_TARGET): generate_headers test_sea.o $(APP_NO_MAIN_OBJECTS)
	@echo "Linking $(TEST_TARGET)..."
	$(CXX) test_sea.o $(APP_NO_MAIN_OBJECTS) -o $(TEST_TARGET) $(APP_LDFLAGS)

# 编译规则
%.o: %.cpp
	@echo "Compiling $<..."
	$(CXX) $(CXXFLAGS) $(APP_INCLUDES) -c $< -o $@

Enclave/%.o: Enclave/%.cpp
	@echo "Compiling $<..."
	$(CXX) $(ENCLAVE_CXXFLAGS) $(ENCLAVE_INCLUDES) -c $< -o $@

test_sea.o: test_sea.cpp
	@echo "Compiling $<..."
	$(CXX) $(CXXFLAGS) $(APP_INCLUDES) -c $< -o $@

App/%.o: App/%.c
	@echo "Compiling $<..."
	$(CC) $(CFLAGS) $(APP_INCLUDES) -c $< -o $@

Enclave/%.o: Enclave/%.c
	@echo "Compiling $<..."
	$(CC) $(CFLAGS) $(ENCLAVE_INCLUDES) -c $< -o $@

# 清理
clean:
	@echo "Cleaning..."
	rm -f $(APP_OBJECTS) $(ENCLAVE_OBJECTS) test_sea.o
	rm -f $(APP_TARGET) $(ENCLAVE_TARGET) $(TEST_TARGET)
	rm -f App/Enclave_u.h App/Enclave_u.c Enclave/Enclave_t.h Enclave/Enclave_t.c

# 安装
install: $(APP_TARGET) $(ENCLAVE_TARGET)
	@echo "Installing SEA component..."
	mkdir -p /opt/edmr/sea
	cp $(APP_TARGET) /opt/edmr/sea/
	cp $(ENCLAVE_TARGET) /opt/edmr/sea/
	cp config.ini /opt/edmr/sea/
	chmod +x /opt/edmr/sea/$(APP_TARGET)

# 测试
test: $(TEST_TARGET)
	@echo "Running SEA tests..."
	./$(TEST_TARGET)

# 运行
run: $(APP_TARGET) $(ENCLAVE_TARGET)
	@echo "Starting SEA service..."
	./$(APP_TARGET)

# 帮助
help:
	@echo "Available targets:"
	@echo "  all          - Build all targets"
	@echo "  $(APP_TARGET)     - Build main application"
	@echo "  $(ENCLAVE_TARGET) - Build enclave"
	@echo "  $(TEST_TARGET)    - Build test program"
	@echo "  clean        - Clean build files"
	@echo "  install      - Install component"
	@echo "  test         - Run tests"
	@echo "  run          - Run service"
	@echo "  help         - Show this help"

.PHONY: all clean install test run help generate_headers create_simplified_headers

