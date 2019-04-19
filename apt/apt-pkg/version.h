// -*- mode: cpp; mode: fold -*-
// Description								/*{{{*/
// $Id: version.h,v 1.2 2002/10/03 16:46:15 niemeyer Exp $
/* ######################################################################

   Version - Versioning system..

   The versioning system represents how versions are compared, represented
   and how dependencies are evaluated. As a general rule versioning
   systems are not compatible unless specifically allowed by the 
   TestCompatibility query.
   
   The versions are stored in a global list of versions, but that is just
   so that they can be queried when someone does 'apt-get -v'. 
   pkgSystem provides the proper means to access the VS for the active
   system.
   
   ##################################################################### */
									/*}}}*/
#ifndef PKGLIB_VERSION_H
#define PKGLIB_VERSION_H

#ifdef __GNUG__
#pragma interface "apt-pkg/version.h"
#endif 

#include <apt-pkg/strutl.h>    
#include <string>

// CNC:2002-07-10
#include <apt-pkg/pkgcache.h>

using std::string;

class pkgVersioningSystem
{
   public:
   // Global list of VS's
   static pkgVersioningSystem **GlobalList;
   static unsigned long GlobalListLen;
   static pkgVersioningSystem *GetVS(const char *Label);
   
   const char *Label;
   
   virtual bool CheckDep(const char *PkgVer,pkgCache::DepIterator Dep)
   	{return CheckDep(PkgVer,Dep->CompareOp,Dep.TargetVer());};
   

   virtual bool CheckDep(const char *PkgVer,int Op,const char *DepVer) = 0;
   virtual string UpstreamVersion(const char *A) = 0;
   
   // See if the given VS is compatible with this one.. 
   virtual bool TestCompatibility(pkgVersioningSystem const &Against) 
                {return this == &Against;};

   pkgVersioningSystem();
   virtual ~pkgVersioningSystem() {};
};


#ifdef APT_COMPATIBILITY
// CNC:2003-02-21 - We're not compiling the deb subsystem.
//#include <apt-pkg/debversion.h>
#endif

#endif

// vim:sts=3:sw=3
