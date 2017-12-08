// -*- mode: cpp; mode: fold -*-
// Description								/*{{{*/
// $Id: cachefile.cc,v 1.2 2002/07/25 18:07:18 niemeyer Exp $
/* ######################################################################
   
   CacheFile - Simple wrapper class for opening, generating and whatnot
   
   This class implements a simple 2 line mechanism to open various sorts
   of caches. It can operate as root, as not root, show progress and so on,
   it transparently handles everything necessary.
   
   ##################################################################### */
									/*}}}*/
// Include Files							/*{{{*/
#ifdef __GNUG__
#pragma implementation "apt-pkg/cachefile.h"
#endif

#include <config.h>

#include <algorithm>
#include <sstream>
#include <string.h>
#include <unistd.h>

#include <apt-pkg/cachefile.h>
#include <apt-pkg/error.h>
#include <apt-pkg/sourcelist.h>
#include <apt-pkg/pkgcachegen.h>
#include <apt-pkg/configuration.h>
#include <apt-pkg/policy.h>
#include <apt-pkg/pkgsystem.h>
#include <apt-pkg/algorithms.h>
#include <apt-pkg/configuration.h>
#include <apt-pkg/strutl.h>
#include <apt-pkg/version.h>
    
#include <apti18n.h>
									/*}}}*/

// CacheFile::CacheFile - Constructor					/*{{{*/
// ---------------------------------------------------------------------
/* */
pkgCacheFile::pkgCacheFile() : Map(0), Cache(0), DCache(0), Policy(0)
{
}
									/*}}}*/
// CacheFile::~CacheFile - Destructor					/*{{{*/
// ---------------------------------------------------------------------
/* */
pkgCacheFile::~pkgCacheFile()
{
   delete DCache;
   delete Policy;
   delete Cache;
   delete Map;
   _system->UnLock(true);
}   
									/*}}}*/
// CacheFile::BuildCaches - Open and build the cache files		/*{{{*/
// ---------------------------------------------------------------------
/* */
bool pkgCacheFile::BuildCaches(OpProgress &Progress,bool WithLock)
{
   if (WithLock == true)
      if (_system->Lock() == false)
	 return false;

   // CNC:2002-07-06
   if (WithLock == false)
      _system->LockRead();
   
   if (_config->FindB("Debug::NoLocking",false) == true)
      WithLock = false;
      
   if (_error->PendingError() == true)
      return false;
   
   // Read the source list
   pkgSourceList List;
   if (List.ReadMainList() == false)
      return _error->Error(_("The list of sources could not be read."));

   // Read the caches
   bool Res = pkgMakeStatusCache(List,Progress,&Map,!WithLock);
   Progress.Done();
   if (Res == false)
      return _error->Error(_("The package lists or status file could not be parsed or opened."));

   /* This sux, remove it someday */
   if (_error->empty() == false)
      _error->Warning(_("You may want to run apt-get update to correct these problems"));

   Cache = new pkgCache(Map);
   if (_error->PendingError() == true)
      return false;
   return true;
}
									/*}}}*/
// CacheFile::Open - Open the cache files, creating if necessary	/*{{{*/
// ---------------------------------------------------------------------
/* */
bool pkgCacheFile::Open(OpProgress &Progress,bool WithLock)
{
   if (BuildCaches(Progress,WithLock) == false)
      return false;
   
   // The policy engine
   Policy = new pkgPolicy(Cache);
   if (_error->PendingError() == true)
      return false;
   if (ReadPinFile(*Policy) == false || ReadPinDir(*Policy) == false)
      return false;
   
   // Create the dependency cache
   DCache = new pkgDepCache(Cache,Policy);
   if (_error->PendingError() == true)
      return false;
   
   DCache->Init(&Progress);
   Progress.Done();
   if (_error->PendingError() == true)
      return false;
   
   return true;
}
									/*}}}*/

// CacheFile::Close - close the cache files				/*{{{*/
// ---------------------------------------------------------------------
/* */
void pkgCacheFile::Close()
{
   delete DCache;
   delete Policy;
   delete Cache;
   delete Map;
   _system->UnLock(true);

   Map = 0;
   DCache = 0;
   Policy = 0;
   Cache = 0;
}
									/*}}}*/
pkgCache *CacheFile::SortCache = 0;

CacheFile::CacheFile(std::ostream &c1out)
	: m_c1out(c1out),
	m_is_root((geteuid() == 0))
{
}

int CacheFile::NameComp(const void *a,const void *b)
{
	if ((*(pkgCache::Package **)a == 0) || (*(pkgCache::Package **)b == 0))
	{
		return *(pkgCache::Package **)a - *(pkgCache::Package **)b;
	}

	const pkgCache::Package &A = **(pkgCache::Package **)a;
	const pkgCache::Package &B = **(pkgCache::Package **)b;

	return strcmp(SortCache->StrP + A.Name,SortCache->StrP + B.Name);
}

void CacheFile::Sort()
{
	List.reset(new pkgCache::Package*[Cache->Head().PackageCount]);
	memset(List.get(), 0, sizeof(pkgCache::Package*) * Cache->Head().PackageCount);

	for (pkgCache::PkgIterator I = Cache->PkgBegin(); not I.end(); ++I)
	{
		List[I->ID] = I;
	}

	SortCache = *this;
	std::qsort(List.get(), Cache->Head().PackageCount, sizeof(pkgCache::Package*), NameComp);
}

bool CacheFile::CheckDeps(bool AllowBroken)
{
	if (_error->PendingError())
	{
		return false;
	}

	// Check that the system is OK
	//if (DCache->DelCount() != 0 || DCache->InstCount() != 0)
	//   return _error->Error("Internal Error, non-zero counts");

	// Apply corrections for half-installed packages
	if (!pkgApplyStatus(*DCache))
	{
		return false;
	}

	// Nothing is broken
	if (DCache->BrokenCount() == 0 || AllowBroken)
	{
		return true;
	}

	// Attempt to fix broken things
	if (_config->FindB("APT::Get::Fix-Broken", false))
	{
		m_c1out << _("Correcting dependencies...") << std::flush;
		if ((!pkgFixBroken(*DCache))|| (DCache->BrokenCount() != 0))
		{
			m_c1out << _(" failed.") << std::endl;
			ShowBroken(m_c1out, *this, true);

			return _error->Error(_("Unable to correct dependencies"));
		}

		if (!pkgMinimizeUpgrade(*DCache))
		{
			return _error->Error(_("Unable to minimize the upgrade set"));
		}

		m_c1out << _(" Done") << std::endl;
	}
	else
	{
		m_c1out << _("You might want to run `install --fix-broken' to correct these.") << std::endl;
		ShowBroken(m_c1out, *this, true);

		return _error->Error(_("Unmet dependencies. Try using --fix-broken."));
	}

	return true;
}

bool CacheFile::BuildCaches(bool WithLock)
{
	OpTextProgress Prog(*_config);
	return pkgCacheFile::BuildCaches(Prog, WithLock);
}

bool CacheFile::Open(bool WithLock)
{
	OpTextProgress Prog(*_config);

	if (!pkgCacheFile::Open(Prog, WithLock))
	{
		return false;
	}

	Sort();

	return true;
}

bool CacheFile::OpenForInstall()
{
	// CNC:2004-03-07 - dont take lock if in download mode
	if (_config->FindB("APT::Get::Print-URIs")
		|| _config->FindB("APT::Get::Download-only"))
	{
		return Open(false);
	}
	else
	{
		return Open(true);
	}
}

bool CacheFile::CanCommit() const
{
	return m_is_root;
}

bool ShowList(std::ostream &out, const std::string &Title, std::string List, const std::string &VersionsList, size_t ScreenWidth)
{
	if (List.empty())
	{
		return true;
	}

	// trim trailing space
	auto NonSpace = List.find_last_not_of(' ');
	if (NonSpace != std::string::npos)
	{
		List = List.erase(NonSpace + 1);
		if (List.empty())
		{
			return true;
		}
	}

	// Account for the leading space
	ScreenWidth -= 3;

	out << Title << std::endl;
	std::string::size_type Start = 0;
	std::string::size_type VersionsStart = 0;
	while (Start < List.size())
	{
		if(_config->FindB("APT::Get::Show-Versions",false)
			&& (VersionsList.size() > 0))
		{
			std::string::size_type End;
			std::string::size_type VersionsEnd;

			End = List.find(' ',Start);
			VersionsEnd = VersionsList.find('\n', VersionsStart);

			out << "   " << std::string(List, Start, End - Start) << " ("
				<< std::string(VersionsList, VersionsStart, VersionsEnd - VersionsStart)
				<< ")" << std::endl;

			if (End == std::string::npos || End < Start)
			{
				End = Start + ScreenWidth;
			}

			Start = End + 1;
			VersionsStart = VersionsEnd + 1;
		}
		else
		{
			std::string::size_type End;

			if (Start + ScreenWidth >= List.size())
			{
				End = List.size();
			}
			else
			{
				End = List.rfind(' ', Start + ScreenWidth);
			}

			if (End == string::npos || End < Start)
			{
				End = Start + ScreenWidth;
			}
			out << "  " << std::string(List, Start, End - Start) << std::endl;
			Start = End + 1;
		}
	}

	return false;
}

void ShowBroken(std::ostream &out, CacheFile &Cache, bool Now)
{
	out << _("The following packages have unmet dependencies:") << std::endl;

	for (unsigned J = 0; J < Cache->Head().PackageCount; ++J)
	{
		pkgCache::PkgIterator I(Cache, Cache.List[J]);

		if (Now)
		{
			if (!Cache[I].NowBroken())
			{
				continue;
			}
		}
		else
		{
			if (!Cache[I].InstBroken())
			{
				continue;
			}
		}

		// Print out each package and the failed dependencies
		out << "  " <<  I.Name() << ":";
		unsigned Indent = strlen(I.Name()) + 3;
		bool First = true;
		pkgCache::VerIterator Ver;

		if (Now)
		{
			Ver = I.CurrentVer();
		}
		else
		{
			Ver = Cache[I].InstVerIter(Cache);
		}

		if (Ver.end())
		{
			out << std::endl;
			continue;
		}

		for (pkgCache::DepIterator D = Ver.DependsList(); !D.end();)
		{
			// Compute a single dependency element (glob or)
			pkgCache::DepIterator Start;
			pkgCache::DepIterator End;
			D.GlobOr(Start, End);

			// CNC:2003-02-22 - IsImportantDep() currently calls IsCritical(), so
			//		     these two are currently doing the same thing. Check
			//		     comments in IsImportantDep() definition.
#if 0
			if (!Cache->IsImportantDep(End))
			{
				continue;
			}
#else
			if (!End.IsCritical())
			{
				continue;
			}
#endif

			if (Now)
			{
				if ((Cache[End] & pkgDepCache::DepGNow) == pkgDepCache::DepGNow)
				{
					continue;
				}
			}
			else
			{
				if ((Cache[End] & pkgDepCache::DepGInstall) == pkgDepCache::DepGInstall)
				{
					continue;
				}
			}

			bool FirstOr = true;
			for (;;)
			{
				if (!First)
				{
					for (unsigned J = 0; J != Indent; ++J)
					{
						out << ' ';
					}
				}

				First = false;

				if (!FirstOr)
				{
					for (unsigned J = 0; J != strlen(End.DepType()) + 3; ++J)
					{
						out << ' ';
					}
				}
				else
				{
					out << ' ' << End.DepType() << ": ";
				}

				FirstOr = false;

				out << Start.TargetPkg().Name();

				// Show a quick summary of the version requirements
				if (Start.TargetVer() != 0)
				{
					out << " (" << Start.CompType() << " " << Start.TargetVer() << ")";
				}

				/* Show a summary of the target package if possible. In the case
				of virtual packages we show nothing */
				pkgCache::PkgIterator Targ = Start.TargetPkg();
				if (Targ->ProvidesList != 0)
				{
					out << ' ';
					pkgCache::VerIterator Ver = Cache[Targ].InstVerIter(Cache);
					if (Now)
					{
						Ver = Targ.CurrentVer();
					}

					if (!Ver.end())
					{
						if (Now)
						{
							ioprintf(out, _("but %s is installed"), Ver.VerStr());
						}
						else
						{
							ioprintf(out, _("but %s is to be installed"), Ver.VerStr());
						}
					}
					else
					{
						if (Cache[Targ].CandidateVerIter(Cache).end())
						{
							if (Targ->ProvidesList == 0)
							{
								out << _("but it is not installable");
							}
							else
							{
								out << _("but it is a virtual package");
							}
						}
						else
						{
							out << (Now?_("but it is not installed"):_("but it is not going to be installed"));
						}
					}
				}

				if (Start != End)
				{
					out << _(" or");
				}

				out << std::endl;

				if (Start == End)
				{
					break;
				}

				++Start;
			}
		}
	}
}

void ShowNew(std::ostream &out, std::ostream &c3out, CacheFile &Cache, size_t ScreenWidth)
{
	/* Print out a list of packages that are going to be installed extra
	to what the user asked */
	std::stringstream List;
	std::stringstream VersionsList;

	for (unsigned J = 0; J < Cache->Head().PackageCount; ++J)
	{
		pkgCache::PkgIterator I(Cache,Cache.List[J]);
		if (Cache[I].NewInstall())
		{
			List << I.Name() << " ";
			VersionsList << Cache[I].CandVersion << "\n";
		}
	}

	if (List.tellp() > 0)
	{
		c3out << "apt-get:install-list:" << List.str() << std::endl;
	}

	ShowList(out, _("The following NEW packages will be installed:"), List.str(), VersionsList.str(), ScreenWidth);
}

void ShowDel(std::ostream &out, std::ostream &c3out, CacheFile &Cache, size_t ScreenWidth)
{
	/* Print out a list of packages that are going to be removed extra
	to what the user asked */
	std::stringstream List, RepList; // CNC:2002-07-25
	std::stringstream VersionsList;

	for (unsigned J = 0; J < Cache->Head().PackageCount; ++J)
	{
		pkgCache::PkgIterator I(Cache,Cache.List[J]);
		if (Cache[I].Delete())
		{
			// CNC:2002-07-25
			bool Obsoleted = false;
			std::string by;

			for (pkgCache::DepIterator D = I.RevDependsList(); !D.end(); ++D)
			{
				if ((D->Type == pkgCache::Dep::Obsoletes)
					&& Cache[D.ParentPkg()].Install()
					&& ((pkgCache::Version*)D.ParentVer() == Cache[D.ParentPkg()].InstallVer)
					&& Cache->VS().CheckDep(I.CurrentVer().VerStr(), D))
				{
					if (Obsoleted)
					{
						by += ", " + string(D.ParentPkg().Name());
					}
					else
					{
						Obsoleted = true;
						by = D.ParentPkg().Name();
					}
				}
			}

			if (Obsoleted)
			{
				RepList << I.Name() << " (by " << by << ")  ";
			}
			else
			{
				if ((Cache[I].iFlags & pkgDepCache::Purge) == pkgDepCache::Purge)
				{
					List << I.Name() << "* ";
				}
				else
				{
					List << I.Name() << " ";
				}
			}

			// CNC:2004-03-09
			VersionsList << I.CurrentVer().VerStr() << "\n";
		}
	}

	// CNC:2002-07-25
	if (RepList.tellp() > 0)
	{
		c3out << "apt-get:replace-list:" << RepList.str() << std::endl;
	}

	ShowList(out, _("The following packages will be REPLACED:"), RepList.str(), VersionsList.str(), ScreenWidth);

	if (List.tellp() > 0)
	{
		c3out << "apt-get:remove-list:" << List.str() << std::endl;
	}

	ShowList(out, _("The following packages will be REMOVED:"), List.str(), VersionsList.str(), ScreenWidth);
}

void ShowKept(std::ostream &out, std::ostream &c3out, CacheFile &Cache, size_t ScreenWidth)
{
	std::stringstream List;
	std::stringstream VersionsList;

	for (unsigned J = 0; J < Cache->Head().PackageCount; ++J)
	{
		pkgCache::PkgIterator I(Cache, Cache.List[J]);

		// Not interesting
		if (Cache[I].Upgrade()
			|| (!Cache[I].Upgradable())
			|| (I->CurrentVer == 0)
			|| Cache[I].Delete())
		{
			continue;
		}

		List << I.Name() << " ";
		VersionsList << Cache[I].CurVersion << " => " << Cache[I].CandVersion << "\n";
	}

	if (List.tellp() > 0)
	{
		c3out << "apt-get:keep-list:" << List.str() << std::endl;
	}

	ShowList(out, _("The following packages have been kept back"), List.str(), VersionsList.str(), ScreenWidth);
}

void ShowUpgraded(std::ostream &out, std::ostream &c3out, CacheFile &Cache, size_t ScreenWidth)
{
	std::stringstream List;
	std::stringstream VersionsList;

	for (unsigned J = 0; J < Cache->Head().PackageCount; ++J)
	{
		pkgCache::PkgIterator I(Cache, Cache.List[J]);

		// Not interesting
		if ((!Cache[I].Upgrade()) || Cache[I].NewInstall())
		{
			continue;
		}

		List << I.Name() << " ";
		VersionsList << Cache[I].CurVersion << " => " << Cache[I].CandVersion << "\n";
	}

	if (List.tellp() > 0)
	{
		c3out << "apt-get:upgrade-list:" << List.str() << std::endl;
	}

	ShowList(out, _("The following packages will be upgraded"), List.str(), VersionsList.str(), ScreenWidth);
}

bool ShowDowngraded(std::ostream &out, std::ostream &c3out, CacheFile &Cache, size_t ScreenWidth)
{
	std::stringstream List;
	std::stringstream VersionsList;
	for (unsigned J = 0; J < Cache->Head().PackageCount; ++J)
	{
		pkgCache::PkgIterator I(Cache, Cache.List[J]);

		// Not interesting
		if ((!Cache[I].Downgrade()) || Cache[I].NewInstall())
		{
			continue;
		}

		List << I.Name() << " ";
		VersionsList << Cache[I].CurVersion << " => " << Cache[I].CandVersion << "\n";
	}

	if (List.tellp() > 0)
	{
		c3out << "apt-get:downgrade-list:" << List.str() << std::endl;
	}

	return ShowList(out, _("The following packages will be DOWNGRADED"), List.str(), VersionsList.str(), ScreenWidth);
}

bool ShowHold(std::ostream &out, std::ostream &c3out, CacheFile &Cache, size_t ScreenWidth)
{
	std::stringstream List;
	std::stringstream VersionsList;

	for (unsigned J = 0; J < Cache->Head().PackageCount; ++J)
	{
		pkgCache::PkgIterator I(Cache,Cache.List[J]);

		if ((Cache[I].InstallVer != (pkgCache::Version *)I.CurrentVer())
				&& (I->SelectedState == pkgCache::State::Hold))
		{
			List << std::string(I.Name()) << " ";
			VersionsList << Cache[I].CurVersion << " => " << Cache[I].CandVersion << "\n";
		}
	}

	if (List.tellp() > 0)
	{
		c3out << "apt-get:hold-list:" << List.str() << std::endl;
	}

	return ShowList(out, _("The following held packages will be changed:"), List.str(), VersionsList.str(), ScreenWidth);
}

bool ShowEssential(std::ostream &out, std::ostream &c3out, CacheFile &Cache, size_t ScreenWidth)
{
	std::stringstream List;
	std::stringstream VersionsList;

	std::unique_ptr<bool[]> Added(new bool[Cache->Head().PackageCount]);

	for (unsigned int I = 0; I != Cache->Head().PackageCount; ++I)
	{
		Added[I] = false;
	}

	for (unsigned J = 0; J < Cache->Head().PackageCount; ++J)
	{
		pkgCache::PkgIterator I(Cache,Cache.List[J]);

		if (((I->Flags & pkgCache::Flag::Essential) != pkgCache::Flag::Essential)
			&& ((I->Flags & pkgCache::Flag::Important) != pkgCache::Flag::Important))
		{
			continue;
		}

		// The essential package is being removed
		if (Cache[I].Delete())
		{
			if (!Added[I->ID])
			{
				// CNC:2003-03-21 - Do not consider a problem if that package is being obsoleted
				//                  by something else.
				bool Obsoleted = false;
				for (pkgCache::DepIterator D = I.RevDependsList(); !D.end(); ++D)
				{
					if ((D->Type == pkgCache::Dep::Obsoletes)
						&& Cache[D.ParentPkg()].Install()
						&& (((pkgCache::Version*)D.ParentVer() == Cache[D.ParentPkg()].InstallVer)
							|| ((pkgCache::Version*)D.ParentVer() == (pkgCache::Version*)D.ParentPkg().CurrentVer()))
						&& Cache->VS().CheckDep(I.CurrentVer().VerStr(), D))
					{
						Obsoleted = true;
						break;
					}
				}

				if (!Obsoleted)
				{
					Added[I->ID] = true;
					List << I.Name() << " ";
				}

				//VersionsList += string(Cache[I].CurVersion) + "\n"; ???
			}
		}

		if (I->CurrentVer == 0)
		{
			continue;
		}

		// Print out any essential package depenendents that are to be removed
		for (pkgCache::DepIterator D = I.CurrentVer().DependsList(); !D.end(); ++D)
		{
			// Skip everything but depends
			if ((D->Type != pkgCache::Dep::PreDepends)
				&& (D->Type != pkgCache::Dep::Depends))
			{
				continue;
			}

			pkgCache::PkgIterator P = D.SmartTargetPkg();
			if (Cache[P].Delete())
			{
				if (Added[P->ID])
				{
					continue;
				}

				// CNC:2003-03-21 - Do not consider a problem if that package is being obsoleted
				//                  by something else.
				bool Obsoleted = false;
				for (pkgCache::DepIterator D = P.RevDependsList(); !D.end(); ++D)
				{
					if ((D->Type == pkgCache::Dep::Obsoletes)
						&& Cache[D.ParentPkg()].Install()
						&& (((pkgCache::Version*)D.ParentVer() == Cache[D.ParentPkg()].InstallVer)
							|| ((pkgCache::Version*)D.ParentVer() == (pkgCache::Version*)D.ParentPkg().CurrentVer()))
						&& Cache->VS().CheckDep(P.CurrentVer().VerStr(), D))
					{
						Obsoleted = true;
						break;
					}
				}

				if (Obsoleted)
				{
					continue;
				}

				Added[P->ID] = true;

				List << P.Name() << "(due to " << I.Name() << ") ";
				//VersionsList += "\n"; ???
			}
		}
	}

	if (List.tellp() > 0)
	{
		c3out << "apt-get:essential-list:" << List.str() << std::endl;
	}

	return ShowList(out,
		_("WARNING: The following essential packages will be removed\n"
		  "This should NOT be done unless you know exactly what you are doing!"),
		List.str(), VersionsList.str(), ScreenWidth);
}

void Stats(std::ostream &out, std::ostream &c3out, pkgDepCache &Dep)
{
	unsigned long Upgrade = 0;
	unsigned long Downgrade = 0;
	unsigned long Install = 0;
	unsigned long ReInstall = 0;
	// CNC:2002-07-29
	unsigned long Replace = 0;
	unsigned long Remove = 0;

	for (pkgCache::PkgIterator I = Dep.PkgBegin(); I.end() == false; ++I)
	{
		if (Dep[I].NewInstall())
		{
			++Install;
		}
		else
		{
			if (Dep[I].Upgrade())
			{
				++Upgrade;
			}
			else
			{
				if (Dep[I].Downgrade())
				{
					++Downgrade;
				}
			}
		}

		// CNC:2002-07-29
		if (Dep[I].Delete())
		{
			bool Obsoleted = false;

			for (pkgCache::DepIterator D = I.RevDependsList(); !D.end(); ++D)
			{
				if ((D->Type == pkgCache::Dep::Obsoletes)
					&& (Dep[D.ParentPkg()].Install())
					&& ((pkgCache::Version*)D.ParentVer() == Dep[D.ParentPkg()].InstallVer)
					&& Dep.VS().CheckDep(I.CurrentVer().VerStr(), D))
				{
					Obsoleted = true;
					break;
				}
			}

			if (Obsoleted)
			{
				++Replace;
			}
			else
			{
				++Remove;
			}
		}
		else if ((Dep[I].iFlags & pkgDepCache::ReInstall) == pkgDepCache::ReInstall)
		{
			++ReInstall;
		}
	}

	c3out << "apt-get:status:upgrade:" << Upgrade << std::endl;
	c3out << "apt-get:status:downgrade:" << Downgrade << std::endl;
	c3out << "apt-get:status:install:" << Install << std::endl;
	c3out << "apt-get:status:re-install:" << ReInstall << std::endl;
	c3out << "apt-get:status:replace:" << Replace << std::endl;
	c3out << "apt-get:status:remove:" << Remove << std::endl;

	ioprintf(out,_("%lu upgraded, %lu newly installed, "), Upgrade,Install);

	if (ReInstall != 0)
	{
		ioprintf(out, _("%lu reinstalled, "), ReInstall);
	}

	if (Downgrade != 0)
	{
		ioprintf(out, _("%lu downgraded, "), Downgrade);
	}

	// CNC:2002-07-29
	if (Replace != 0)
	{
		ioprintf(out, _("%lu replaced, "), Replace);
	}

	// CNC:2002-07-29
	ioprintf(out, _("%lu removed and %lu not upgraded.\n"), Remove, Dep.KeepCount());

	if (Dep.BadCount() != 0)
	{
		ioprintf(out, _("%lu not fully installed or removed.\n"), Dep.BadCount());
	}
}

bool pkgDoAuto(std::ostream &c1out, const CommandLine &CmdL, int &auto_mark_changed, pkgDepCache &Dep)
{
	if (CmdL.FileList[1] == nullptr)
	{
		return _error->Error(_("No packages found"));
	}

	bool MarkAuto = (strcasecmp(CmdL.FileList[0], "auto") == 0);
	int AutoMarkChanged = 0;

	for (const char **I = CmdL.FileList + 1; *I != 0; ++I)
	{
		auto pkgiter = Dep.FindPkg(*I);
		if (!pkgiter.end())
		{
			if ((pkgiter->CurrentState == pkgCache::State::NotInstalled) && (!Dep[pkgiter].NewInstall()))
			{
				ioprintf(c1out, _("%s can not be marked as it is not installed.\n"), pkgiter.Name());
				continue;
			}

			else if (((Dep[pkgiter].Flags & pkgCache::Flag::Auto) == pkgCache::Flag::Auto) == MarkAuto)
			{
				if (!MarkAuto)
				{
					ioprintf(c1out,_("%s was already set to manually installed.\n"), pkgiter.Name());
				}
				else
				{
					ioprintf(c1out,_("%s was already set to automatically installed.\n"), pkgiter.Name());
				}

				continue;
			}

			if (!MarkAuto)
			{
				ioprintf(c1out,_("%s set to manually installed.\n"), pkgiter.Name());
			}
			else
			{
				ioprintf(c1out,_("%s set to automatically installed.\n"), pkgiter.Name());
			}

			Dep.MarkAuto(pkgiter, MarkAuto);
			++AutoMarkChanged;
		}
	}

	auto_mark_changed = AutoMarkChanged;

	return true;
}

bool pkgDoShowAuto(std::ostream &cout, const CommandLine &CmdL, pkgDepCache &Dep)
{
	std::vector<string> packages;

	bool const ShowAuto = (strcasecmp(CmdL.FileList[0], "showauto") == 0);
	bool const ShowState = (strcasecmp(CmdL.FileList[0], "showstate") == 0);

	if (CmdL.FileList[1] == nullptr)
	{
		packages.reserve(Dep.Head().PackageCount / 3);
		for (pkgCache::PkgIterator P = Dep.PkgBegin(); !P.end(); ++P)
		{
			if ((P->CurrentState == pkgCache::State::Installed) || (Dep[P].Install()))
			{
				bool current_state_is_auto = ((Dep[P].Flags & pkgCache::Flag::Auto) == pkgCache::Flag::Auto);

				if (ShowState)
				{
					std::stringstream str;
					str << P.Name() << " " << (current_state_is_auto ? "auto" : "manual");
					packages.push_back(str.str());
				}
				else if (current_state_is_auto == ShowAuto)
				{
					packages.push_back(P.Name());
				}
			}
		}
	}
	else
	{
		{
			size_t filelist_size = 0;
			for (const char **I = CmdL.FileList + 1; *I != 0; ++I)
			{
				++filelist_size;
			}

			packages.reserve(filelist_size);
		}

		for (const char **I = CmdL.FileList + 1; *I != 0; ++I)
		{
			auto pkgiter = Dep.FindPkg(*I);
			if (!pkgiter.end())
			{
				if ((pkgiter->CurrentState == pkgCache::State::Installed) || (Dep[pkgiter].Install()))
				{
					bool current_state_is_auto = ((Dep[pkgiter].Flags & pkgCache::Flag::Auto) == pkgCache::Flag::Auto);
					if (ShowState)
					{
						std::stringstream str;
						str << pkgiter.Name() << " " << (current_state_is_auto ? "auto" : "manual");
						packages.push_back(str.str());
					}
					else if (current_state_is_auto == ShowAuto)
					{
						packages.push_back(pkgiter.Name());
					}
				}
			}
		}
	}

	std::sort(packages.begin(), packages.end());

	for (std::vector<std::string>::const_iterator I = packages.begin(); I != packages.end(); ++I)
	{
		cout << *I << std::endl;
	}

	return true;
}
