// -*- mode: cpp; mode: fold -*-
// Description								/*{{{*/
// $Id: rpmversion.h,v 1.1 2002/07/23 17:54:51 niemeyer Exp $
/* ######################################################################

   RPM Version - Versioning system for RPM

   This implements the RPM versioning system.
   
   ##################################################################### */
									/*}}}*/
#ifndef PKGLIB_RPMVERSION_H
#define PKGLIB_RPMVERSION_H

#ifdef __GNUG__
#pragma interface "apt-pkg/rpmversion.h"
#endif 

#include <apt-pkg/version.h>
#include <apt-pkg/strutl.h>    
    
int CompareEVRDT(const char *aEVR, const char *aD, int aT,
		 const char *bEVR, const char *bD, int bT);

class rpmVersioningSystem : public pkgVersioningSystem
{     
   public:
   
   virtual bool CheckDep(const char *PkgVer,int Op,const char *DepVer);
   virtual bool CheckDep(const char *PkgVer,pkgCache::DepIterator Dep);
   virtual string UpstreamVersion(const char *A);

   rpmVersioningSystem();
};

extern rpmVersioningSystem rpmVS;

#endif
