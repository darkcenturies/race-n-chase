"""Bounded save records and classic stats compatibility in the pinned engine."""
import re

def patch_stats(source, stored_tyres=None):
    start=source.index('void CStats::LoadStats(')
    end=source.index('\n}',start)+2
    fields=re.findall(r'CopyFromBuf\(buf, (\w+)\);',source[start:end])
    if stored_tyres is None:
        if len(fields)!=53 or fields[-1]!='TyresPopped':
            raise ValueError('Pinned Extended stats fields changed')
        stored_tyres = fields.pop()
    elif len(fields)!=52 or fields[-1]!='LastMissionPassedName':
        raise ValueError('Pinned Hezkore stats fields changed')
    body='''void CStats::LoadStats(uint8 *buf, uint32 size)
{
    gta2k_save::ReadStats(buf,size,'''+stored_tyres+''',
        '''+',\n        '.join(fields)+''');
}'''
    return '#include "StatsSerialization.h"\n'+source[:start]+body+source[end:]

def patch_storage(source):
    old='\tsize = align4bytes(size);\\\n\tif (!ReadDataFromFile(file, work_buff, size))\\\n\t\treturn false;\\\n\tbuf = work_buff;\\'
    new='''\tif(size > sizeof(work_buff)) { PcSaveHelper.nErrorCode=SAVESTATUS_ERR_LOAD_READ; CloseFile(file); return false; }\\
\tsize = align4bytes(size);\\
\tif (!ReadDataFromFile(file, work_buff, size))\\
\t\treturn false;\\
    if(!gta2k_save::ValidBlock(++gta2kBlockIndex,work_buff,size)) { PcSaveHelper.nErrorCode=SAVESTATUS_ERR_LOAD_READ; CloseFile(file); return false; }\\
\tbuf = work_buff;\\'''
    if source.count(old)!=1:raise ValueError('Pinned block loader changed')
    source=source.replace(old,new)
    marker='    const int gta2kSimpleVars = gta2k_save::SimpleVariablesSize(work_buff, size);'
    source=source.replace(marker,'    unsigned gta2kBlockIndex=0;\n'+marker)
    old='\t\tif (blocksize > align4bytes(sizeof(work_buff)))\n\t\t\tblocksize = sizeof(work_buff) - sizeof(uint32);'
    if source.count(old)!=1:raise ValueError('Pinned checksum reader changed')
    source=source.replace(old,'''        if(blocksize < 4 || uint32(blocksize) > sizeof(work_buff) || blocksize % 4) {
            CloseFile(file); return false;
        }''')
    marker='\t\tCheckSum += ((uint8*)&blocksize)[0];'
    if source.count(marker)!=1:raise ValueError('Pinned checksum block changed')
    source=source.replace(marker,'''        if(!gta2k_save::ValidBlock(blocknum,work_buff,blocksize)) {
            CloseFile(file); return false;
        }
'''+marker)
    source=source.replace('\tint32 _checkSum;','\tif(blocknum < BLOCK_COUNT) { CloseFile(file); return false; }\n\tint32 _checkSum;')
    return source
