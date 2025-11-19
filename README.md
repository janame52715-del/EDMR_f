================================================================================
EDMR Distributed System Component Detailed Documentation
================================================================================

This document provides detailed descriptions of the five core components of the
EDMR (Encrypted Distributed Multi-keyword Retrieval) distributed system:
STO, SEA, DEC, VER, and COM. Each component has its specific functions and configurations.

================================================================================
I. STO (Storage) Component - Storage Component
================================================================================

1.1 STO Component Function Overview
--------------------------------------------------------------------------------
The STO component is the core storage layer of the EDMR system, responsible for:
- Storing encrypted document data and indexes
- Managing Red-Black Tree (RBTree) index structures
- Providing document storage and retrieval services
- Supporting keyword search and vector search
- Supporting encrypted search (based on trapdoor)
- Managing dictionary and IDF (Inverse Document Frequency) data
- Supporting multi-dataset management and switching
- Providing HTTP API interfaces for other components to call

STO runs in a normal environment (non-SGX Enclave) and provides data storage
and retrieval services for other components.

1.2 STO Component Configuration Details
--------------------------------------------------------------------------------
Configuration file location: STO/config.ini

[server] - Server Configuration
  - port = 8001
    Description: HTTP service listening port, default 8001
  
  - host = 0.0.0.0
    Description: Service binding address, 0.0.0.0 means listening on all network interfaces
  
  - max_connections = 100
    Description: Maximum number of concurrent connections
  
  - timeout_ms = 5000
    Description: Request timeout time (milliseconds)

[storage] - Storage Configuration
  - data_path = /opt/EDMR_f/STO/ds_data
    Description: Data storage root directory for storing document data
  
  - index_path = /tmp/sto_data/index
    Description: Index file storage path
  
  - backup_path = /tmp/sto_data/backup
    Description: Backup file storage path
  
  - max_file_size = 1073741824
    Description: Maximum file size limit (bytes), default 1GB
  
  - cleanup_interval = 3600
    Description: Interval for cleaning temporary files (seconds), default 3600 seconds (1 hour)

[logging] - Logging Configuration
  - level = INFO
    Description: Log level (DEBUG/INFO/WARN/ERROR)
  
  - file = /tmp/sto_data/logs/storage.log
    Description: Log file path
  
  - max_size = 10485760
    Description: Maximum size of a single log file (bytes), default 10MB
  
  - max_files = 5
    Description: Number of log file rotations, keeping at most 5 historical log files

[performance] - Performance Configuration
  - cache_size = 1000
    Description: Cache size for caching frequently used data
  
  - thread_pool_size = 8
    Description: Thread pool size for concurrent request processing
  
  - batch_size = 100
    Description: Batch processing size for batch operations

1.3 STO Component Main API Interfaces
--------------------------------------------------------------------------------
- GET /health - Health check
- POST /store-document - Store encrypted document
- GET /retrieve-document - Retrieve specified document
- POST /build-index - Build index from dataset path
- POST /build-index-from-uploads - Build index from uploaded files
- POST /search - Search based on query vector
- POST /search-encrypted - Encrypted search based on trapdoor
- GET /statistics - Get service statistics
- GET /dict-idf - Get dictionary and IDF information
- POST /upload-dict-idf - Upload dictionary and IDF files
- GET /datasets - List all datasets
- GET /storage-usage - Get storage usage statistics (by dataset)

================================================================================
II. SEA (Search and Encryption Assistant) Component - Search and Encryption Assistant Component
================================================================================

2.1 SEA Component Function Overview
--------------------------------------------------------------------------------
The SEA component is the search and encryption assistant component of the EDMR system, responsible for:
- Securely executing trapdoor generation in SGX Enclave
- Generating encrypted search trapdoors based on user requests
- Communicating with STO component to execute encrypted search
- Storing and managing trapdoor keys
- Providing encrypted search service interfaces
- Managing dictionary and IDF data (obtained from STO)
- Supporting automatic decryption functionality (through DEC component)

The SEA component runs in SGX Enclave to ensure the security of trapdoor generation and search processes.

2.2 SEA Component Configuration Details
--------------------------------------------------------------------------------
Configuration file location: SEA/config.ini

[Server] - HTTP Server Configuration
  - port = 8081
    Description: HTTP service listening port, default 8081
  
  - max_connections = 100
    Description: Maximum number of concurrent connections
  
  - timeout_ms = 30000
    Description: Request timeout time (milliseconds), default 30 seconds

[Enclave] - Enclave Configuration
  - enclave_path = ./enclave.so
    Description: Enclave file path (unsigned version)
  
  - enclave_id = 1
    Description: Enclave ID identifier

[Search] - Search Configuration
  - max_results = 100
    Description: Maximum number of search results
  
  - default_top_k = 10
    Description: Default number of top-k results returned
  
  - search_timeout_ms = 5000
    Description: Search timeout time (milliseconds)

[Logging] - Logging Configuration
  - log_level = INFO
    Description: Log level (DEBUG/INFO/WARN/ERROR)
  
  - log_file = ./logs/sea.log
    Description: Log file path
  
  - max_log_size = 10MB
    Description: Maximum size of a single log file
  
  - max_log_files = 5
    Description: Number of log file rotations

[Statistics] - Statistics Configuration
  - enable_statistics = true
    Description: Whether to enable statistics functionality
  
  - statistics_interval_ms = 60000
    Description: Statistics information update interval (milliseconds)

[STO Integration] - STO Integration Configuration
  - sto_host = 127.0.0.1
    Description: STO component host address
  
  - sto_port = 8001
    Description: STO component port number

[DEC Integration] - DEC Integration Configuration (read from config.ini)
  - dec_host = 127.0.0.1
    Description: DEC component host address (for automatic decryption)
  
  - dec_port = 8003
    Description: DEC component port number

[VER Integration] - VER Integration Configuration
  - ver_host = 127.0.0.1
    Description: VER component host address (for DU identity authentication)
  
  - ver_port = 8011
    Description: VER component port number

2.3 SEA Component Main Functional Modules
--------------------------------------------------------------------------------
- TrapdoorGenerator (Trapdoor Generator): Generates encrypted search trapdoors in Enclave
- EncryptedSearchExecutor (Encrypted Search Executor): Executes encrypted search operations
- SearchService (Search Service): Manages search service and HTTP interfaces
- HTTP API: Provides search interfaces and statistics interfaces

2.4 SEA Component Main API Interfaces
--------------------------------------------------------------------------------
- GET /health - Health check
- POST /search - Execute encrypted search
- GET /statistics - Get statistics information

================================================================================
III. DEC (Decryption) Component - Decryption Component
================================================================================

3.1 DEC Component Function Overview
--------------------------------------------------------------------------------
The DEC component is the decryption component of the EDMR system, responsible for:
- Securely executing document decryption in SGX Enclave
- Decrypting documents using AES-256-CBC algorithm
- Managing decryption keys
- Providing document decryption service interfaces
- Supporting batch document decryption
- Managing document mapping
- Integrating with STO component to read encrypted documents
- Integrating with COM component to send decrypted plaintext documents
- Providing key management functionality

The DEC component runs in SGX Enclave to ensure the security of the decryption process,
preventing keys and plaintext data from leaking to untrusted environments.

3.2 DEC Component Configuration Details
--------------------------------------------------------------------------------
Configuration file location: DEC/config.ini

[server] - Server Configuration
  - port = 8003
  - host = 0.0.0.0
  - max_connections = 100
  - timeout_ms = 5000

[enclave] - Enclave Configuration
  - enclave_path = enclave.signed.so
  - enclave_config = Enclave/Enclave.config.xml
  - enclave_key = Enclave/Enclave_private.pem

[decryption] - Decryption Configuration
  - key_size = 32
  - master_key_size = 32
  - max_keys = 1000
  - key_rotation_interval = 86400

[com_communication] - COM Component Communication Configuration
  - com_host = localhost
  - com_port = 8004
  - com_timeout = 5000
  - batch_size = 100

[logging] - Logging Configuration
  - level = INFO
  - file = /tmp/dec_data/logs/decryption.log
  - max_size = 10485760
  - max_files = 5

[performance] - Performance Configuration
  - cache_size = 1000
  - thread_pool_size = 8
  - batch_size = 100

3.3 DEC Component Enclave Configuration
--------------------------------------------------------------------------------
Enclave configuration file: DEC/Enclave/Enclave.config.xml

  - StackMaxSize = 0x40000 (256KB)
  
  - HeapMaxSize = 0x100000 (1MB)
  
  - TCSNum = 10
  
  - DisableDebug = 0

3.4 DEC Component Main Functional Modules
--------------------------------------------------------------------------------
- AESDecryptor (AES Decryptor): Executes AES-256-CBC decryption
- DocumentDecryptor (Document Decryptor): Manages document decryption workflow
- DocumentMapper (Document Mapper): Manages mapping from index document ID to real document path
- KeyManager (Key Manager): Manages decryption keys

3.5 DEC Component Main API Interfaces
--------------------------------------------------------------------------------
- POST /decrypt - Decrypt single document
- POST /batch-decrypt - Batch decrypt documents
- GET /statistics - Get decryption statistics
- GET /health - Health check

3.6 DEC Component Key Management
--------------------------------------------------------------------------------
- Fixed Key Mode: Uses a fixed AES key
- Dynamic Key Mode: Supports adding, deleting, and rotating decryption keys
- Key Encryption: Uses master key to encrypt stored decryption keys

================================================================================
IV. VER (Verification) Component - Verification Component
================================================================================

4.1 VER Component Function Overview
--------------------------------------------------------------------------------
The VER component is the identity verification component of the EDMR system, responsible for:
- Securely executing identity verification in SGX Enclave
- Managing DO (Data Owner) and DU (Data User) identities
- Building Merkle trees for identity verification
- Verifying DO identity
- Verifying DU identity (belonging to a specific DO)
- Providing identity verification service interfaces
- Supporting batch identity verification
- Providing identity verification statistics

The VER component runs in SGX Enclave to ensure the security of the verification process,
preventing identity information leakage.

4.2 VER Component Configuration Details
--------------------------------------------------------------------------------
The VER component is mainly configured through code, without an independent config.ini file. Main configuration items:

[Server] - HTTP Server Configuration
  - port = 8010 (default)
  - host = 0.0.0.0

[Enclave] - Enclave Configuration
  - enclave_path = enclave.signed.so
  - StackMaxSize = 0x400000 (4MB)
  - HeapMaxSize = 0x800000 (8MB)
  - TCSNum = 1

4.3 VER Component Main Functional Modules
--------------------------------------------------------------------------------
- Core (Core Verification Engine): Executes Merkle tree construction and verification in Enclave
- VerifyService (Verification Service): Manages verification service and HTTP interfaces
- MerkleTree (Merkle Tree): Manages DO and DU Merkle tree structures

4.4 VER Component Main API Interfaces
--------------------------------------------------------------------------------
- POST /build-trees 
- POST /verify-do 
- POST /verify-du 
- GET /statistics 

4.5 VER Component Merkle Tree Structure
--------------------------------------------------------------------------------
- DO Tree: Builds a Merkle tree containing DU list for each DO
- DO Set Tree: Merkle tree containing all DOs
- Verification Process: Verifies DO or DU identity through Merkle proofs

================================================================================
V. COM (Computation) Component - Computation Component
================================================================================

5.1 COM Component Function Overview
--------------------------------------------------------------------------------
The COM component is the computation component of the EDMR system, responsible for:
- Securely executing various computation tasks in SGX Enclave
- Supporting multiple computation types (statistics, machine learning, data analysis, etc.)
- Processing decrypted plaintext documents
- Providing computation service interfaces
- Supporting batch computation
- Supporting CSV dataset loading and preprocessing
- Providing accuracy and confidence assessment of computation results

The COM component runs in SGX Enclave to ensure the security of computation processes,
protecting computation data and algorithms.

5.2 COM Component Configuration Details
--------------------------------------------------------------------------------
Configuration file location: COM/config.ini

[server] - Server Configuration
  - port = 8004
  - host = 0.0.0.0
  - max_connections = 100
  - timeout_ms = 5000

[enclave] - Enclave Configuration
  - enclave_path = enclave.signed.so
  - enclave_config = Enclave/Enclave.config.xml
  - enclave_key = Enclave/Enclave_private.pem

[computation] - Computation Configuration
  - max_document_size = 10485760
  - max_batch_size = 100
  - default_accuracy_threshold = 0.8
  - default_confidence_threshold = 0.75

[algorithms] - Algorithm Configuration
  - linear_regression_enabled = true
  - logistic_regression_enabled = true
  - decision_tree_enabled = true
  - random_forest_enabled = true
  - svm_enabled = true
  - kmeans_enabled = true
  - naive_bayes_enabled = true
  - knn_enabled = true
  - pca_enabled = true

[logging] - Logging Configuration
  - level = INFO
  - file = /tmp/com_data/logs/computation.log
  - max_size = 10485760
  - max_files = 5

[performance] - Performance Configuration
  - cache_size = 1000
  - thread_pool_size = 8
  - batch_size = 100

5.3 COM Component Supported Computation Types
--------------------------------------------------------------------------------
- SUM (Summation)
- DIFFERENCE (Difference)
- MEAN (Mean)
- VARIANCE (Variance)
- SORT (Sorting)
- MAXIMUM (Maximum)
- MINIMUM (Minimum)
- SEARCH (Search: Linear/Binary)
- LINEAR_REGRESSION (Linear Regression)
- LOGISTIC_REGRESSION (Logistic Regression)
- WELCH_TTEST (Welch's t-test: Two independent sample mean difference test)

5.4 COM Component Main Functional Modules
--------------------------------------------------------------------------------
- ComputationEngine (Computation Engine Base Class): Base class for all computation engines
- Various specific computation engines: SumEngine, MeanEngine, VarianceEngine, etc.
- ComputationService (Computation Service): Manages computation service and HTTP interfaces
- CSVLoader (CSV Loader): Loads and preprocesses CSV datasets

5.5 COM Component Main API Interfaces
--------------------------------------------------------------------------------
- POST /compute - Execute computation task
- POST /batch-compute - Batch execute computation tasks
- GET /supported-types - Get supported computation types
- GET /statistics - Get computation statistics
- GET /health - Health check
- POST /load-dataset - Load CSV dataset
- POST /compute-on-dataset - Execute computation on dataset

================================================================================
VI. Component Integration Relationships
================================================================================

6.1 Component Communication Relationships
--------------------------------------------------------------------------------
- STO ↔ SEA: SEA obtains dictionary and IDF data from STO, SEA sends encrypted search requests to STO
- STO ↔ DEC: STO generates document mapping CSV for DEC use, DEC reads encrypted documents from STO
- DEC ↔ COM: DEC sends decrypted plaintext documents to COM for computation
- SEA ↔ VER: SEA calls VER for DU identity authentication when needed

6.2 Data Flow
--------------------------------------------------------------------------------
1. Data Storage Flow:
   Client uploads document → STO receives → STO stores encrypted document

2. Search Flow:
   User search request → SEA generates trapdoor → SEA sends encrypted search to STO → STO returns search results

3. Decryption Flow:
   Decryption request → DEC reads encrypted document → DEC decrypts in Enclave → DEC sends plaintext to COM

4. Computation Flow:
   COM receives plaintext document → COM executes computation in Enclave → COM returns computation results

5. Identity Verification Flow:
   Identity verification request → VER verifies in Enclave → VER returns verification results

================================================================================
VII. System Deployment Requirements
================================================================================

7.1 Hardware Requirements
--------------------------------------------------------------------------------
- CPU supporting Intel SGX
- Sufficient EPC (Enclave Page Cache) memory
- Sufficient system memory and storage space


7.2 Software Requirements
--------------------------------------------------------------------------------
- OS Version: Alibaba Cloud Linux 3
- Kernel Version: 5.10.134-19.1.al8.x86_64
- Intel SGX SDK 2.19+
- GCC 10.2.1
- G++ 10.2.1
- Make 4.2.1
- CMake 3.26.5
- OpenSSL library
- OpenCV library
- libcurl library
- pthread library

