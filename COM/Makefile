# Simplified Makefile for COM Computation Component
# This version focuses on the core functionality without complex SGX paths

CXX = g++
CC = gcc

# SGX SDK paths (adjust as needed for your server)
# 尝试自动检测SGX SDK路径
SGX_SDK ?= /opt/intel/sgxsdk
ifeq ($(shell test -d $(SGX_SDK) || echo notfound),notfound)
    SGX_SDK := /opt/sgxsdk
endif
ifeq ($(shell test -d $(SGX_SDK) || echo notfound),notfound)
    SGX_SDK := /usr/local/sgxsdk
endif

SGX_MODE ?= HW
SGX_ARCH ?= x64

# Include paths
SGX_COMMON_FLAGS := -m64
SGX_LIBRARY_PATH := $(SGX_SDK)/lib64

# 检测sgx_edger8r和sgx_sign的实际位置
# 优先使用 bin/x64/ 路径，如果不存在则使用 bin/ 路径
ifeq ($(shell test -f $(SGX_SDK)/bin/x64/sgx_edger8r && echo yes),yes)
    SGX_EDGER8R := $(SGX_SDK)/bin/x64/sgx_edger8r
    SGX_ENCLAVE_SIGNER := $(SGX_SDK)/bin/x64/sgx_sign
else
    SGX_EDGER8R := $(SGX_SDK)/bin/sgx_edger8r
    SGX_ENCLAVE_SIGNER := $(SGX_SDK)/bin/sgx_sign
endif

# App Settings
App_Include_Paths := -IApp -I$(SGX_SDK)/include
App_C_Flags := $(SGX_COMMON_FLAGS) -fPIC -Wno-attributes $(App_Include_Paths) -std=c11 -O2
App_Cpp_Flags := $(SGX_COMMON_FLAGS) -fPIC -Wno-attributes $(App_Include_Paths) -std=c++14 -O2
App_Link_Flags := $(SGX_COMMON_FLAGS) -L$(SGX_LIBRARY_PATH) -lsgx_urts -lpthread

# Enclave Settings
Enclave_Include_Paths := -IEnclave -I$(SGX_SDK)/include -I$(SGX_SDK)/include/tlibc -I$(SGX_SDK)/include/libcxx
Enclave_C_Flags := $(Enclave_Include_Paths) -nostdinc -fvisibility=hidden -fpie -fstack-protector -std=c11
Enclave_Cpp_Flags := $(Enclave_Include_Paths) -nostdinc -fvisibility=hidden -fpie -fstack-protector -std=c++14 -nostdinc++
Enclave_Link_Flags := -Wl,--no-undefined -nostdlib -nodefaultlibs -nostartfiles \
	-L$(SGX_LIBRARY_PATH) \
	-Wl,--whole-archive -lsgx_trts -Wl,--no-whole-archive \
	-Wl,--start-group -lsgx_tstdc -lsgx_tcxx -lsgx_tcrypto -lsgx_tservice -Wl,--end-group \
	-Wl,-Bstatic -Wl,-Bsymbolic -Wl,--no-undefined \
	-Wl,-pie,-eenclave_entry -Wl,--export-dynamic \
	-Wl,--defsym,__ImageBase=0 -Wl,--gc-sections \
	-Wl,--version-script=Enclave/Enclave.lds

# App source files
App_Cpp_Files := App/App.cpp App/CSVLoader.cpp App/OCallImpl.cpp App/HttpServer.cpp
App_C_Files := App/Enclave_u.c
App_Cpp_Objects := $(App_Cpp_Files:.cpp=.o)
App_Main_Object := App/App.o
App_Lib_Objects := App/CSVLoader.o App/OCallImpl.o App/HttpServer.o
App_C_Objects := $(App_C_Files:.c=.o)

# Enclave source files
Enclave_Cpp_Files := Enclave/Enclave.cpp
Enclave_C_Files := Enclave/Enclave_t.c
Enclave_Cpp_Objects := $(Enclave_Cpp_Files:.cpp=.o)
Enclave_C_Objects := $(Enclave_C_Files:.c=.o)

# Targets
App_Name := app
Enclave_Name := enclave.so
Signed_Enclave_Name := enclave.signed.so
Test_Name := test_com
Test_CSV_Name := test_csv
Test_All_Name := test_all_computations

.DEFAULT_GOAL := all

.PHONY: all clean distclean test test-csv test-all run check-sgx help

# 检查SGX SDK是否正确安装
check-sgx:
	@echo "Checking SGX SDK installation..."
	@if [ ! -d "$(SGX_SDK)" ]; then \
		echo "Error: SGX SDK not found at $(SGX_SDK)"; \
		echo "Please install SGX SDK or set SGX_SDK environment variable"; \
		echo "Example: export SGX_SDK=/path/to/sgxsdk"; \
		exit 1; \
	fi
	@if [ ! -f "$(SGX_EDGER8R)" ]; then \
		echo "Error: sgx_edger8r not found at $(SGX_EDGER8R)"; \
		echo "Current SGX_SDK: $(SGX_SDK)"; \
		exit 1; \
	fi
	@echo "✓ SGX SDK found at: $(SGX_SDK)"

all: check-sgx $(App_Name) $(Signed_Enclave_Name)

######## EDL Generation ########

App/Enclave_u.h App/Enclave_u.c: Enclave/Enclave.edl
	@echo "Generating untrusted bridge..."
	@$(SGX_EDGER8R) --untrusted Enclave/Enclave.edl --search-path $(SGX_SDK)/include --untrusted-dir App --search-path Enclave

Enclave/Enclave_t.h Enclave/Enclave_t.c: Enclave/Enclave.edl
	@echo "Generating trusted bridge..."
	@$(SGX_EDGER8R) --trusted Enclave/Enclave.edl --search-path $(SGX_SDK)/include --trusted-dir Enclave

######## App Objects ########

App/%.o: App/%.cpp App/Enclave_u.h
	@echo "Compiling $<..."
	@$(CXX) $(App_Cpp_Flags) -c $< -o $@


App/Enclave_u.o: App/Enclave_u.c
	@echo "Compiling $<..."
	@$(CC) $(App_C_Flags) -c $< -o $@

# Explicit rule for OCallImpl (ensures make knows how to build it)
App/OCallImpl.o: App/OCallImpl.cpp
	@echo "Compiling $<..."
	@$(CXX) $(App_Cpp_Flags) -c $< -o $@

test_com.o: test_com.cpp App/Enclave_u.h
	@echo "Compiling $<..."
	@$(CXX) $(App_Cpp_Flags) -c $< -o $@

test_csv.o: test_csv.cpp App/Enclave_u.h
	@echo "Compiling $<..."
	@$(CXX) $(App_Cpp_Flags) -c $< -o $@

test_all_computations.o: test_all_computations.cpp App/Enclave_u.h
	@echo "Compiling $<..."
	@$(CXX) $(App_Cpp_Flags) -c $< -o $@

######## App Target ########

$(App_Name): $(App_Main_Object) $(App_Lib_Objects) $(App_C_Objects)
	@echo "Linking $@..."
	@$(CXX) $^ -o $@ $(App_Link_Flags)
	@echo "Build App successfully!"

######## Test Targets ########

$(Test_Name): test_com.o $(App_Lib_Objects) $(App_C_Objects)
	@echo "Linking $@..."
	@$(CXX) $^ -o $@ $(App_Link_Flags)
	@echo "Build Test successfully!"

$(Test_CSV_Name): test_csv.o $(App_Lib_Objects) $(App_C_Objects)
	@echo "Linking $@..."
	@$(CXX) $^ -o $@ $(App_Link_Flags)
	@echo "Build CSV Test successfully!"

$(Test_All_Name): test_all_computations.o $(App_Lib_Objects) $(App_C_Objects)
	@echo "Linking $@..."
	@$(CXX) $^ -o $@ $(App_Link_Flags)
	@echo "Build All Computations Test successfully!"

######## Enclave Objects ########

Enclave/%.o: Enclave/%.cpp Enclave/Enclave_t.h
	@echo "Compiling $<..."
	@$(CXX) $(Enclave_Cpp_Flags) -c $< -o $@

Enclave/Enclave_t.o: Enclave/Enclave_t.c
	@echo "Compiling $<..."
	@$(CC) $(Enclave_C_Flags) -c $< -o $@

######## Enclave Target ########

$(Enclave_Name): $(Enclave_Cpp_Objects) $(Enclave_C_Objects)
	@echo "Linking $@..."
	@$(CXX) $^ -o $@ $(Enclave_Link_Flags)
	@echo "Build Enclave successfully!"

$(Signed_Enclave_Name): $(Enclave_Name)
	@if [ ! -f "Enclave/Enclave_private.pem" ]; then \
		echo "Error: Missing Enclave/Enclave_private.pem"; \
		echo "Please generate manually:"; \
		echo "  openssl genrsa -out Enclave/Enclave_private.pem -3 3072"; \
		echo "  chmod 600 Enclave/Enclave_private.pem"; \
		exit 1; \
	fi
	@echo "Signing enclave..."
	@$(SGX_ENCLAVE_SIGNER) sign -key Enclave/Enclave_private.pem -enclave $(Enclave_Name) -out $@ -config Enclave/Enclave.config.xml
	@echo "Sign Enclave successfully!"

######## Clean ########

clean:
	@echo "Cleaning build artifacts..."
	@rm -f $(App_Name) $(Test_Name) $(Test_CSV_Name) $(Test_All_Name) $(Enclave_Name) $(Signed_Enclave_Name)
	@rm -f $(App_Cpp_Objects) $(App_C_Objects) $(Enclave_Cpp_Objects) $(Enclave_C_Objects)
	@rm -f Enclave_u.* Enclave_t.* test_com.o test_csv.o test_all_computations.o
	@echo "✓ Clean successfully!"

# 完全清理（包括私钥）
distclean: clean
	@echo "Removing private key..."
	@rm -f Enclave/Enclave_private.pem
	@echo "✓ Full clean completed!"

######## Test ########

test: $(Test_Name) $(Signed_Enclave_Name)
	@echo "Running basic tests..."
	@./$(Test_Name)

test-csv: $(Test_CSV_Name) $(Signed_Enclave_Name)
	@echo "Running CSV data tests..."
	@if [ -f "data/diabetic_data.csv" ]; then \
		ln -sf data/diabetic_data.csv diabetic_data.csv 2>/dev/null || cp data/diabetic_data.csv diabetic_data.csv; \
		fi
	@./$(Test_CSV_Name)

test-all: $(Test_All_Name) $(Signed_Enclave_Name)
	@echo "Running all computations tests..."
	@if [ -f "data/diabetic_data.csv" ]; then \
		ln -sf data/diabetic_data.csv diabetic_data.csv 2>/dev/null || cp data/diabetic_data.csv diabetic_data.csv; \
		fi
	@./$(Test_All_Name)

run: $(App_Name) $(Signed_Enclave_Name)
	@echo "========================================"
	@echo "Starting COM Computation Service..."
	@echo "========================================"
	@echo "Service will listen on: 0.0.0.0:8004"
	@echo "Press Ctrl+C to stop"
	@echo "========================================"
	@./$(App_Name)

help:
	@echo "========================================"
	@echo "COM Computation Component - Makefile"
	@echo "========================================"
	@echo ""
	@echo "Available targets:"
	@echo ""
	@echo "  make              - Build everything (default)"
	@echo "  make all          - Same as 'make'"
	@echo "  make clean        - Clean build artifacts"
	@echo "  make distclean    - Clean everything including private key"
	@echo ""
	@echo "  make test         - Run basic tests"
	@echo "  make test-csv     - Run CSV data tests"
	@echo "  make test-all     - Run all 10 algorithms tests (recommended)"
	@echo ""
	@echo "  make run          - Start COM service (port 8004)"
	@echo ""
	@echo "  make check-sgx    - Check SGX SDK installation"
	@echo "  make generate-key - Generate new Enclave private key"
	@echo "  make help         - Show this help message"
	@echo ""
	@echo "========================================"
	@echo "Quick workflow:"
	@echo "========================================"
	@echo ""
	@echo "  1. First time build:"
	@echo "     export SGX_SDK=/opt/intel/sgxsdk"
	@echo "     source \$$SGX_SDK/environment"
	@echo "     make"
	@echo ""
	@echo "  2. Run tests:"
	@echo "     make test-all"
	@echo ""
	@echo "  3. Start service:"
	@echo "     make run"
	@echo ""
	@echo "========================================"
	@echo "Implemented algorithms: 10"
	@echo "========================================"
	@echo ""
	@echo "  Statistics (8):"
	@echo "    1. Sum           - 求和"
	@echo "    2. Difference    - 求差"
	@echo "    3. Mean          - 求均值"
	@echo "    4. Variance      - 求方差"
	@echo "    5. Sort          - 排序"
	@echo "    6. Maximum       - 求最大值"
	@echo "    7. Minimum       - 求最小值"
	@echo "    8. Search        - 搜索"
	@echo ""
	@echo "  Machine Learning (2):"
	@echo "    9. Linear Regression  - 线性回归"
	@echo "   10. Logistic Regression - 逻辑回归"
	@echo ""
	@echo "========================================"


