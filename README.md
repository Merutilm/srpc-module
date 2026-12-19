# srpc-module
Segment-based Recursive Pattern-approximate Compression.<br/>
Header-only lightweight module

Currently, only pattern matches starting at index 1 are compressed

## Usage
Compress while generating, iterate without decompressing

`SRPC::Processor`
compressed array generator. <br/>

`SRPC::Utils`
some utilities

`SRPC::Segment`
internal struct of everything

`SRPC::Data`
compressed array

`SRPC::Cursor`
transform uncompressed index to compressed index 

`SRPC::DataView`
data + cursor

## AI
- Code-generation : None
- Algorithm : None
- Debugging : None
- Validating : Claude Sonnet 5.5