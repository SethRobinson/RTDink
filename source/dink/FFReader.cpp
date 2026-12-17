#include "PlatformPrecomp.h"
#include "FFReader.h"

FFReader::FFReader()
{
	m_fp = NULL;
}

FFReader::~FFReader()
{
	Kill();
}

void FFReader::Kill()
{
	if (m_fp)
	{
		fclose(m_fp);
		m_fp = NULL;
	}

	m_fileHeader.clear();
	m_fileSize = 0;
	m_bUsingBaseDinkFF = false;
	m_error = ERROR_NONE;
}

int FFReader::GetFFRecordIndexFromFileName(const string &fName)
{
	assert(m_fp);

	for (unsigned int i=0; i < m_fileHeader.size(); i++)
	{
		if (strcmp(fName.c_str(), m_fileHeader[i].name) == 0)
			return i;
	}

	return -1;
}

bool FFReader::DoesFileExist( const string &fName, const string &fFirstFrame )
{

	//LogMsg("Checking for  %s", (m_basePath+fName).c_str());
	
	bool bUsingDMODDirOnly = false;


	if (fFirstFrame != fName && !m_dmodGamePath.empty())
	{
		//what if load part of a sequence from the DMOD dir, but part from the DInk dir? That would be bad
		if (FileExists(m_dmodGamePath + m_basePath + fFirstFrame))
		{
			bUsingDMODDirOnly = true;
		}
	}

	if (m_fp)
	{
		if (
			(!m_bUsingBaseDinkFF || !bUsingDMODDirOnly) &&
			(GetFFRecordIndexFromFileName(fName) != -1)
			) return true;
	}

	if (!m_dmodGamePath.empty())
	{
		if (FileExists(m_dmodGamePath+m_basePath+fName)) return true;
	}
	
	if (!bUsingDMODDirOnly && FileExists(m_gamePath+m_basePath+fName))
	{
		return true;
	}
	

	return false;
}

void FFReader::Init( const string &gamePath, const string &dmodGamePath, const string &basePath, bool bUsingDinkPak )
{

	if (m_basePath == basePath && m_dmodGamePath == dmodGamePath)
	{
		//optimization, detect when we don't have to reload this
		return;
	}

	Kill();

	m_dmodBasePath = basePath;

	if (!bUsingDinkPak)
	{
		m_gamePath = GetBaseAppPath()+gamePath;
		m_basePath = basePath;

	} else
	{
		//using dink.pak
		m_basePath = gamePath+basePath;
		
	}
	
	m_dmodGamePath = dmodGamePath;
	//first scan for an .ff file
	assert(!m_fp);

	

	if (!dmodGamePath.empty())
	{
		m_fp = fopen((m_dmodGamePath+m_dmodBasePath+"dir.ff").c_str(), "rb");
	}
	
	if (!m_fp)
	{
		m_fp = fopen((m_gamePath+m_basePath+"dir.ff").c_str(), "rb");

		if (m_fp)
		{
			m_bUsingBaseDinkFF = true;
		}
	}

	if (!m_fp) return; //no ff to scan in this case

	//The index is a count followed by that many entries.  The file may come from a DMOD, so the count is only
	//believed as far as the file is long, and a name is only read as far as its 13 bytes go.
	fseek(m_fp, 0, SEEK_END);
	m_fileSize = ftell(m_fp);
	fseek(m_fp, 0, SEEK_SET);

	int32 totalFiles = 0;
	FFFileInfo f;
	if (m_fileSize < (long)sizeof(int32) || fread(&totalFiles, sizeof(int32), 1, m_fp) != 1) totalFiles = 0;

	const long entriesThatFit = (m_fileSize - (long)sizeof(int32)) / (long)sizeof(FFFileInfo);
	if (totalFiles < 0 || totalFiles > entriesThatFit)
	{
		LogMsg("dir.ff in %s says it has %d entries, the file only has room for %d", m_basePath.c_str(), (int)totalFiles, (int)rt_max(entriesThatFit, 0L));
		totalFiles = (int32)rt_max(entriesThatFit, 0L);
	}

	m_fileHeader.reserve(totalFiles);

	for (int i=0; i < totalFiles; i++)
	{
		if (fread(&f, sizeof(f), 1, m_fp) != 1) break;
		f.name[sizeof(f.name)-1] = 0;
		ToLowerCase(f.name);
		m_fileHeader.push_back(f);
	}
	
		//LogMsg("FFScanning %s, %d entries", basePath.c_str(), m_fileHeader.size());

}

//the entry whose offset is where this one's data ends, or -1 if the index stops before one
int FFReader::GetNextFFIndex(int index)
{
	if (index < 0 || index+1 >= (int)m_fileHeader.size()) return -1;

	if (m_fileHeader[index+1].offset != 0)
	{
		return index+1;
	}

	if (index+2 >= (int)m_fileHeader.size()) return -1;
	return index+2;
}

void FFReader::SetError(eErrorType error)
{
	m_error = error;
	if (error == ERROR_LOW_MEM)
	{
		GetBaseApp()->SetLastError(BaseApp::ERROR_MEM);
	}
}

uint8 * FFReader::LoadFFIntoMemory(int index, int *pSizeOut)
{
	//an entry's data runs from its offset to the next entry's: both come from the file, so both are checked
	//against it (and each other) before they become a size to allocate and read
	const int nextIndex = GetNextFFIndex(index);
	if (nextIndex == -1)
	{
		LogMsg("dir.ff in %s: can't tell where %s ends", m_basePath.c_str(), m_fileHeader[index].name);
		return NULL;
	}

	const int startOffset = m_fileHeader[index].offset;
	const int endOffset = m_fileHeader[nextIndex].offset;

	if (startOffset < 0 || endOffset < startOffset || endOffset > m_fileSize)
	{
		LogMsg("dir.ff in %s: %s has a bad position (%d to %d, the file is %d bytes)", m_basePath.c_str(), m_fileHeader[index].name,
			startOffset, endOffset, (int)m_fileSize);
		return NULL;
	}

	int byteSize = endOffset-startOffset;
	if (pSizeOut) *pSizeOut = byteSize;

	fseek(m_fp, startOffset, SEEK_SET);


	uint8 *pMem = new uint8[byteSize+1]; //extra one for a null we're going to attach
	
#ifdef _DEBUG
/*
	if (Random(60) == 1)
	{
		//fake a memory error
		SAFE_DELETE_ARRAY(pMem);
		
	}
*/
#endif
	if (!pMem)
	{
		LogError("Out of mem!");
		SetError(ERROR_LOW_MEM);
		return NULL;
	}

	pMem[byteSize] = 0; //ending null, useful if we loaded a text file
	const size_t bytesRead = fread(pMem, 1, byteSize, m_fp);
	if (bytesRead < (size_t)byteSize) memset(pMem+bytesRead, 0, byteSize-bytesRead);
	return pMem;
}

inline bool ends_with(const std::string & value, const std::string & ending)
{
	if (ending.size() > value.size()) return false;
	return std::equal(ending.rbegin(), ending.rend(), value.rbegin());
}

inline bool isBmpFile(const std::string& path)
{
	return ends_with(path, ".bmp");
}

inline std::string getPngPath(const std::string& path)
{
	return path.substr(0, path.size() - 4) + ".png";
}

uint8 * FFReader::LoadFileIntoMemory( string const &fName, int *pSizeOut, const string &fFirstFrame)
{
	
#ifdef _DEBUG
	//LogMsg("loading for  %s", (m_basePath+fName).c_str());
#endif
	uint8 *pBuff = NULL;

	bool bUsingDMODDirOnly = false;


	if (fFirstFrame != fName && !m_dmodGamePath.empty())
	{
		//what if load part of a sequence from the DMOD dir, but part from the DInk dir? That would be bad
		if (FileExists(m_dmodGamePath + m_basePath + fFirstFrame) ||
			(isBmpFile(fFirstFrame) && FileExists(getPngPath(m_dmodGamePath + m_basePath + fFirstFrame))))
		{
			bUsingDMODDirOnly = true;
		}
	}

	if (m_fp)
	{
		if (m_bUsingBaseDinkFF && !m_dmodGamePath.empty())
		{
			//you know what?  Let's do a last minute try in the dmod dir as well.

			if (isBmpFile(fName) && FileExists(getPngPath(m_dmodGamePath + m_dmodBasePath + fName)))
			{
				//pBuff = LoadFileIntoMemoryBasic(m_dmodGamePath+m_basePath+fName, &len, false, false);
				pBuff = GetFileManager()->Get(getPngPath(m_dmodGamePath + m_dmodBasePath + fName), pSizeOut, false);

				if (!pBuff) SetError(ERROR_LOW_MEM);
				return pBuff;
			}
			else if (FileExists(m_dmodGamePath + m_dmodBasePath + fName))
			{
				//pBuff = LoadFileIntoMemoryBasic(m_dmodGamePath+m_basePath+fName, &len, false, false);
				pBuff = GetFileManager()->Get(m_dmodGamePath + m_dmodBasePath + fName, pSizeOut, false);

				if (!pBuff) SetError(ERROR_LOW_MEM);
				return pBuff;
			}
		}

		if (!bUsingDMODDirOnly)
		{
			int index = GetFFRecordIndexFromFileName(fName);

			if (index != -1)
			{
				//we found it!
				return LoadFFIntoMemory(index, pSizeOut);
			}
		}
	}
	


		if (!m_dmodGamePath.empty())
		{
			if (isBmpFile(fName) && FileExists(getPngPath(m_dmodGamePath + m_dmodBasePath + fName)))
			{
				pBuff = GetFileManager()->Get(getPngPath(m_dmodGamePath + m_dmodBasePath + fName), pSizeOut, false);
				if (!pBuff) SetError(ERROR_LOW_MEM);
				return pBuff;
			}
			else if (FileExists(m_dmodGamePath+m_dmodBasePath+fName))
			{
				pBuff = GetFileManager()->Get(m_dmodGamePath+m_dmodBasePath+fName, pSizeOut,false);
				if (!pBuff) SetError(ERROR_LOW_MEM);
				return pBuff;
			}
		}

		if (!bUsingDMODDirOnly)
		{
			if (isBmpFile(fName) && FileExists(getPngPath(m_gamePath + m_basePath + fName)))
			{
				pBuff = GetFileManager()->Get(getPngPath(m_gamePath + m_basePath + fName), pSizeOut, false);
				if (*pSizeOut == UINT_MAX) SetError(ERROR_LOW_MEM);
				return pBuff;
			}
			else if (FileExists(m_gamePath + m_basePath + fName))
			{
				pBuff = GetFileManager()->Get(m_gamePath + m_basePath + fName, pSizeOut, false);
				if (*pSizeOut == UINT_MAX) SetError(ERROR_LOW_MEM);
				return pBuff;
			}
		}

	
	return NULL;
}

