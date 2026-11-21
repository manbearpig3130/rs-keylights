// riffloop's calls into the movie (its root's functions: one string in, one out, 15 characters at most each way, so
// the game's strings stay in their own bytes): the next change made here ("" none), and the mouse's button
function RskTake(a)
{
   return mScene == null ? "" : mScene.TakeChange();
}
function RskKey(a)
{
   if(mScene != null)
   {
      mScene.OnKey(Number(a));
   }
   return "";
}
function RskPointer(a)
{
   var at = a.split(",");
   if(mScene != null && at.length == 2)
   {
      mScene.Pointer(Number(at[0]),Number(at[1]));
   }
   return "";
}
function RskDebug(a)
{
   return mScene == null ? "-" : Math.round(mScene.mPointerX) + "," + Math.round(mScene.mPointerY) + (mScene.mActive ? " a" : " i");
}
function RskMouse(a)
{
   if(mScene != null)
   {
      mScene.Mouse(a == "1");
   }
   return "";
}
