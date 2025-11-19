############################
# VER (SGX) Makefile (参考 SEA)
############################

CXX = g++
CC  = gcc

SGX_SDK = /opt/intel/sgxsdk
SGX_MODE := HW
SGX_ARCH ?= x64
SGX_DEBUG ?= 1

COMMON_INCLUDES = -I. -I$(SGX_SDK)/include
APP_INCLUDES    = $(COMMON_INCLUDES) -IApp
ENCLAVE_INCLUDES = -I$(SGX_SDK)/include \
                   -I$(SGX_SDK)/include/tlibc \
                   -I$(SGX_SDK)/include/libcxx \
                   -I$(SGX_SDK)/include/libcxx/c++/v1 \
                   -I$(SGX_SDK)/include/libcxxabi \
                   -IEnclave \
                   -I.

CXXFLAGS = -std=c++14 -fPIC -O2 -Wall -Wextra
CFLAGS   = -fPIC -O2 -Wall -Wextra
ENCLAVE_CXXFLAGS = -std=c++14 -fPIC -O2 -Wall -Wextra -D_GLIBCXX_USE_CXX11_ABI=0 -nostdinc++

URTS_LIB    := -lsgx_urts
UAE_LIB     := -lsgx_uae_service
TRTS_LIB    := -lsgx_trts
TSTDC_LIB   := -lsgx_tstdc
TCXX_LIB    := -lsgx_tcxx
TCRYPTO_LIB := -lsgx_tcrypto
TSERVICE_LIB:= -lsgx_tservice

APP_LDFLAGS     = -L$(SGX_SDK)/lib64 $(URTS_LIB) $(UAE_LIB) -lpthread -lssl -lcrypto
ENCLAVE_LDFLAGS = -Wl,--no-undefined -nostdlib -nodefaultlibs -nostartfiles \
                  -L$(SGX_SDK)/lib64 \
                  -Wl,--whole-archive $(TRTS_LIB) -Wl,--no-whole-archive \
                  -Wl,--start-group $(TSTDC_LIB) $(TCXX_LIB) $(TCRYPTO_LIB) $(TSERVICE_LIB) -lgcc_eh -lgcc -Wl,--end-group \
                  -Wl,-Bsymbolic -Wl,-pie,-eenclave_entry \
                  -Wl,--version-script=Enclave/Enclave.lds \
                  -Wl,--defsym=__ImageBase=0 -Wl,--export-dynamic -Wl,-u,g_global_data \
                  -Wl,-z,noexecstack -Wl,-z,relro -Wl,-z,now

ENCLAVE_SO        := enclave.so
ENCLAVE_SIGNED_SO := enclave.signed.so
ENCLAVE_KEY       := Enclave/Enclave_private.pem
ENCLAVE_CONFIG    := Enclave/Enclave.config.xml
SGX_SIGN_BIN      := $(SGX_SDK)/bin/sgx_sign

APP_SOURCES = App/App.cpp App/HttpServer.cpp App/VerifyService.cpp App/VerifyApi.cpp App/OCall.cpp
ENCLAVE_SOURCES = Enclave/Enclave.cpp

GENERATED_APP_SOURCES = App/Enclave_u.c
GENERATED_ENCLAVE_SOURCES = Enclave/Enclave_t.c

APP_OBJECTS = $(APP_SOURCES:.cpp=.o) $(GENERATED_APP_SOURCES:.c=.o)
ENCLAVE_OBJECTS = $(ENCLAVE_SOURCES:.cpp=.o) $(GENERATED_ENCLAVE_SOURCES:.c=.o)

APP_TARGET = ver_service
ENCLAVE_TARGET = enclave.so

all: $(APP_TARGET) $(ENCLAVE_TARGET)

$(ENCLAVE_KEY):
	@echo "Ensuring enclave private key..."
	@if [ ! -f "$(ENCLAVE_KEY)" ]; then \
		openssl genrsa -3 -out $(ENCLAVE_KEY) 3072 >/dev/null 2>&1 || openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -pkeyopt rsa_keygen_pubexp:3 -out $(ENCLAVE_KEY) >/dev/null 2>&1; \
		echo "Generated $(ENCLAVE_KEY)"; \
	fi

$(ENCLAVE_CONFIG):
	@echo "Ensuring enclave config..."
	@if [ ! -f "$(ENCLAVE_CONFIG)" ]; then \
		echo "<?xml version=\"1.0\" encoding=\"UTF-8\"?>" > $(ENCLAVE_CONFIG); \
		echo "<EnclaveConfiguration><ProdID>0</ProdID><ISVSVN>0</ISVSVN><StackMaxSize>0x400000</StackMaxSize><HeapMaxSize>0x800000</HeapMaxSize><TCSNum>1</TCSNum><TCSPolicy>1</TCSPolicy><DisableDebug>0</DisableDebug></EnclaveConfiguration>" >> $(ENCLAVE_CONFIG); \
	fi

generate_headers:
	@echo "Generating SGX headers..."
	$(SGX_SDK)/bin/sgx_edger8r --search-path Enclave --search-path $(SGX_SDK)/include --search-path $(SGX_SDK)/include/edl Enclave/Enclave.edl --untrusted --untrusted-dir App
	$(SGX_SDK)/bin/sgx_edger8r --search-path Enclave --search-path $(SGX_SDK)/include --search-path $(SGX_SDK)/include/edl Enclave/Enclave.edl --trusted --trusted-dir Enclave
	@if [ -f "Enclave/Enclave_t.c" ]; then \
		sed -i 's/#include <mbusafecrt.h>/#include <string.h>/g' Enclave/Enclave_t.c; \
		awk 'NR==1{print "#include <string.h>"; \
		            print "static inline int memcpy_s(void* d, size_t ds, const void* s, size_t n){ if (ds<n) return 1; memcpy(d,s,n); return 0; }"; \
		            print "static inline int memcpy_verw_s(void* d, size_t ds, const void* s, size_t n){ if (ds<n) return 1; memcpy(d,s,n); return 0; }"; }{print}' Enclave/Enclave_t.c > Enclave/Enclave_t.c.tmp && mv Enclave/Enclave_t.c.tmp Enclave/Enclave_t.c; \
	fi

$(APP_TARGET): generate_headers $(APP_OBJECTS)
	$(CXX) $(APP_OBJECTS) -o $(APP_TARGET) $(APP_LDFLAGS)
	@echo "[Hint] Run: make sign (to generate enclave.signed.so)"

$(GENERATED_APP_SOURCES:.c=.o): $(GENERATED_APP_SOURCES)
	$(CC) $(CFLAGS) $(APP_INCLUDES) -c $< -o $@
$(GENERATED_ENCLAVE_SOURCES:.c=.o): $(GENERATED_ENCLAVE_SOURCES)
	$(CC) $(CFLAGS) $(ENCLAVE_INCLUDES) -c $< -o $@

$(ENCLAVE_TARGET): generate_headers $(ENCLAVE_OBJECTS)
	$(CC) $(ENCLAVE_OBJECTS) -o $(ENCLAVE_TARGET) $(ENCLAVE_LDFLAGS)

sign: $(ENCLAVE_TARGET) $(ENCLAVE_KEY) $(ENCLAVE_CONFIG)
	$(SGX_SIGN_BIN) sign -key $(ENCLAVE_KEY) -enclave $(ENCLAVE_SO) -out $(ENCLAVE_SIGNED_SO) -config $(ENCLAVE_CONFIG)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) $(APP_INCLUDES) -c $< -o $@

Enclave/%.o: Enclave/%.cpp
	$(CXX) $(ENCLAVE_CXXFLAGS) $(ENCLAVE_INCLUDES) -c $< -o $@

App/%.o: App/%.c
	$(CC) $(CFLAGS) $(APP_INCLUDES) -c $< -o $@
Enclave/%.o: Enclave/%.c
	$(CC) $(CFLAGS) $(ENCLAVE_INCLUDES) -c $< -o $@

clean:
	rm -f $(APP_OBJECTS) $(ENCLAVE_OBJECTS) $(APP_TARGET) $(ENCLAVE_TARGET)
	rm -f App/Enclave_u.* Enclave/Enclave_t.*

.PHONY: all clean generate_headers sign



