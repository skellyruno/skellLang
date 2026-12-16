$ErrorActionPreference='Stop'
$src=Get-Content lang/benchmarks/bench_geometric.cpp -Raw
$src.Replace('std::trunc(x) != x','double(U(x)) != x').Replace('repeats=128','repeats=1024') | Set-Content native36b/strong.cpp -Encoding ascii
@((Get-Content vs36.cmd | Select-Object -First 2),'cd native36b','cl /nologo /O2 /fp:strict /arch:AVX2 /std:c++17 /EHsc /c strong.cpp || exit /b 1','for %%i in (table lut4 lut8) do link /nologo strong.obj prior.obj scalar.obj %%i.obj /OUT:strong_%%i.exe || exit /b 1') | Set-Content strong36.cmd -Encoding ascii
./strong36.cmd
if($LASTEXITCODE){throw 'build'}
$myProcess=Get-Process -Id $PID
$old=$myProcess.ProcessorAffinity
try {
 $myProcess.ProcessorAffinity=64
 foreach($variant in 'table','lut4','lut8','lut8','lut4','table'){
   $file="native36b/strong_${variant}_1.csv"
   if(Test-Path $file){$file="native36b/strong_${variant}_2.csv"}
   & "./native36b/strong_$variant.exe" > $file
   if($LASTEXITCODE){throw 'mismatch'}
 }
} finally {$myProcess.ProcessorAffinity=$old}
