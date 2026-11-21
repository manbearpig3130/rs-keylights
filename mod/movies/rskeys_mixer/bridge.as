// riffloop's calls into the movie (its root's functions: one string in, one out, 15 characters at most each way, so
// the game's strings stay in their own bytes): the next change made here ("" none), the keys, the pointer, its page
// (the Launchkey's mixer's), and the mouse's button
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
function RskPage(a)
{
   if(mScene != null)
   {
      mScene.SetPage(a,false);
   }
   return "";
}
function RskMouse(a)
{
   if(mScene != null)
   {
      mScene.Mouse(a == "1");
   }
   return "";
}
