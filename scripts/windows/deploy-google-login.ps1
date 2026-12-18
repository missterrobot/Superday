# Requires the Superday project owner's temporary Google Cloud CLI session.
# No client credential ever appears in this script, its arguments or the build context.
param(
    [string]$Gcloud = "gcloud.cmd",
    [ValidateSet("Prepare","Publish","Status")] [string]$Action = "Status"
)
$ErrorActionPreference = 'Stop'
$project = 'superday-517904'
$region = 'us-central1'
$service = 'superday-login'
$secret = 'superday-desktop-oauth'
$syncSecret = 'superday-account-sync-v1'
$clientId = '539452296319-1iqt5qeiacq018s2pk1sapcpv2h51g48.apps.googleusercontent.com'
$runtime = "$service@$project.iam.gserviceaccount.com"
$builder = "$service-build@$project.iam.gserviceaccount.com"
$folder = (Resolve-Path -LiteralPath "$PSScriptRoot\..\..\services\google-login").Path
$env:CLOUDSDK_CORE_DISABLE_FILE_LOGGING='true'
function Invoke-SuperdayCloud {
    & $Gcloud @args --project=$project --quiet
    if ($LASTEXITCODE) { throw "Google Cloud operation failed: $($args[0]) $($args[1])" }
}
$number = Invoke-SuperdayCloud projects describe $project --format="value(projectNumber)"
if ($number -ne '539452296319') { throw "Unexpected Google Cloud project" }
$billing = Invoke-SuperdayCloud billing projects describe $project --format="value(billingAccountName)"
if (!$billing) { throw 'Superday needs an active linked Cloud Billing account.' }
if ($Action -eq "Status") {
    Invoke-SuperdayCloud run services list --region=$region --filter="metadata.name=$service" --format="value(status.url)"
    exit 0
}
if ($Action -eq "Prepare") {
    Invoke-SuperdayCloud services enable billingbudgets.googleapis.com run.googleapis.com secretmanager.googleapis.com cloudbuild.googleapis.com artifactregistry.googleapis.com iam.googleapis.com
    # Google's service-specific spend cap uses estimated gross cost before credits.
    $token = Invoke-SuperdayCloud auth print-access-token
    $headers = @{Authorization = "Bearer $token"; 'x-goog-user-project' = $project}
    $uri = "https://billingbudgets.googleapis.com/v1/$billing/budgets"
    $existing = Invoke-RestMethod -Method Get -Uri $uri -Headers $headers
    $name = "Superday Cloud Run monthly spend cap"
    $cap = @($existing.budgets | Where-Object displayName -eq $name)
    if (!$cap.Count) {
        $body = @{
            displayName = $name
            budgetFilter = @{projects=@("projects/$number");services=@('services/152E-C115-5142');creditTypesTreatment='EXCLUDE_ALL_CREDITS';calendarPeriod='MONTH'}
            amount = @{specifiedAmount=@{units='5';nanos=0}}
            thresholdRules = @(@{thresholdPercent=0.5},@{thresholdPercent=0.8},@{thresholdPercent=1.0})
            notificationsRule = @{enableProjectLevelRecipients=$true}
            spendCap = @{inputState='CONFIGURED'}
        }
        $cap = @(Invoke-RestMethod -Method Post -Uri $uri -Headers $headers -ContentType 'application/json' -Body ($body | ConvertTo-Json -Depth 8))
    }
    $headers = $null
    $token = $null
    $limit = $cap[0]
    if ($limit.spendCap.outputState -ne 'CONFIGURED' -or $limit.budgetFilter.services -notcontains 'services/152E-C115-5142' -or
        $limit.budgetFilter.projects -notcontains "projects/$number" -or $limit.amount.specifiedAmount.units -ne 5) {
        throw 'Could not verify the Superday Cloud Run spend cap.'
    }
    "Configured Cloud Run spend cap of 5 $($limit.amount.specifiedAmount.currencyCode) per month"
    $accounts = @(Invoke-SuperdayCloud iam service-accounts list --format="value(email)")
    foreach ($account in @($runtime,$builder)) {
        if ($accounts -notcontains $account) {
            Invoke-SuperdayCloud iam service-accounts create ($account.Split('@')[0]) --display-name="Superday $($account.Split('@')[0])"
        }
    }
    Invoke-SuperdayCloud projects add-iam-policy-binding $project --member="serviceAccount:$builder" --role=roles/run.builder --condition=None --format="none"
    $secrets = @(Invoke-SuperdayCloud secrets list --format="value(name)")
    if (!($secrets | Where-Object {($_ -split '/')[-1] -eq $secret})) {
        Invoke-SuperdayCloud secrets create $secret --replication-policy=automatic
    }
    Invoke-SuperdayCloud secrets add-iam-policy-binding $secret --member="serviceAccount:$runtime" --role=roles/secretmanager.secretAccessor --format="none"
    "Prepared the sign-in service. Supply the app credential using Secret Manager before publishing."
    exit 0
}
$version = Invoke-SuperdayCloud secrets versions list $secret --filter="state=ENABLED" --sort-by="~createTime" --limit=1 --format="value(name)"
if (!$version) { throw 'No active desktop credential in Secret Manager.' }
$version = ($version -split '/')[-1]
# Permanent root of existing account keys. Never auto-create, rotate or
# substitute a later version during deployment.
$syncState = Invoke-SuperdayCloud secrets versions describe 1 --secret=$syncSecret --format="value(state)"
if ($syncState -ne "ENABLED") { throw "Original sync secret version is unavailable." }
Push-Location $folder
try {
    $files = @(Invoke-SuperdayCloud meta list-files-for-upload)
    if (Compare-Object @('Dockerfile','pages.mjs','server.mjs') $files) { throw 'Unexpected build context.' }
    Invoke-SuperdayCloud run deploy $service --source=. --region=$region --service-account=$runtime --build-service-account="projects/$project/serviceAccounts/$builder" --no-invoker-iam-check --min=0 --max=1 --max-instances=1 --cpu=1 --cpu-throttling --no-cpu-boost --memory=256Mi --timeout=15s --concurrency=4 --set-env-vars="CLIENT_ID=$clientId" --set-secrets="CLIENT_SECRET=$($secret):$version,SYNC_ROOT_V1=$($syncSecret):1"
} finally { Pop-Location }
$response = Invoke-RestMethod -Uri "https://$service-$number.$region.run.app/health"
if (!$response.ok) { throw "Cloud Run service health check failed." }
"Verified Superday sign-in service"
